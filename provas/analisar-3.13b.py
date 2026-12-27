# Prova 3.13b: gera as imagens e os tons, e mede a cena montada no retrato e na gravacao.
import sys
import wave
import numpy as np
import av

L, A = 1920, 1080


def salvar(nome, q):
    c = av.open(nome, 'w', format='image2'); s = c.add_stream('png', rate=1); s.width, s.height, s.pix_fmt = q.shape[1], q.shape[0], 'rgb24'
    for p in s.encode(av.VideoFrame.from_ndarray(q, format='rgb24')): c.mux(p)
    for p in s.encode(): c.mux(p)
    c.close()


def abrir(nome):
    c = av.open(nome); q = next(c.decode(video=0)).to_ndarray(format='rgb24').astype(np.int32); c.close(); return q


def perto(q, cor, t=24):
    return (np.abs(q - np.array(cor)).max(axis=2) <= t)


def gerar(pasta):
    y, x = np.mgrid[0:A, 0:L]
    palco = np.zeros((A, L, 3), np.uint8); palco[:] = (240, 130, 20)
    palco[(x - 960) ** 2 + (y - 540) ** 2 <= 300 ** 2] = (255, 255, 255)   # um circulo: se esticar, vira oval
    slides = np.zeros((A, L, 3), np.uint8); slides[:] = (240, 220, 60)
    libras = np.zeros((A, L, 3), np.uint8); libras[:] = (200, 60, 200)
    for n, q in (('palco', palco), ('slides', slides), ('libras', libras)): salvar(f'{pasta}/{n}.png', q)
    t = np.arange(48000 * 60) / 48000.0
    for f in (1000, 2500):
        s = (0.25 * np.sin(2 * np.pi * f * t) * 32767).astype('<i2')
        w = wave.open(f'{pasta}/tom-{f}.wav', 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000); w.writeframes(np.column_stack([s, s]).tobytes()); w.close()


def cena(nome):
    q = abrir(nome); h, w, _ = q.shape
    # borda azul da camera redonda (fica do lado esquerdo, em cima)
    azul = perto(q, (0x2F, 0x6B, 0xFF), 40)
    cx, cy = int(w * .15), int(h * .36)
    linha = np.nonzero(azul[cy])[0]; col = np.nonzero(azul[:, cx])[0]
    larg = linha.max() - linha.min() + 1 if len(linha) else 0; alt = col.max() - col.min() + 1 if len(col) else 0
    branco = perto(q, (255, 255, 255), 30)
    lb = np.nonzero(branco[cy, cx - 260:cx + 260])[0]; cb = np.nonzero(branco[cy - 260:cy + 260, cx])[0]
    bl = lb.max() - lb.min() + 1 if len(lb) else 0; ba = cb.max() - cb.min() + 1 if len(cb) else 0
    mag = perto(q, (200, 60, 200), 30); ys, xs = np.nonzero(mag)
    lib = 'nao'; onde = ''
    if len(xs) > 2000:
        x0, x1, y0, y1 = xs.min() / w * 100, xs.max() / w * 100, ys.min() / h * 100, ys.max() / h * 100
        onde = ' caixa=%.1f..%.1f x %.1f..%.1f' % (x0, x1, y0, y1)
        cheia = mag[ys.min():ys.max(), xs.min():xs.max()].mean()
        lib = 'por_cima' if cheia > .97 and abs((x0 + x1) / 2 - 35) < 2.5 and abs((y0 + y1) / 2 - 59) < 2.5 else 'fora_do_lugar'
    f = q[int(h * .985), int(w * .5)]
    print('CENA circulo=%s (%d x %d) esticada=%s (bola %d x %d) libras=%s%s fundo=%s %s' % (
        'ok' if larg > 300 and abs(larg - alt) <= 2 else 'RUIM', larg, alt, 'nao' if bl > 100 and abs(bl - ba) <= 3 else 'SIM', bl, ba, lib, onde,
        'verde' if abs(f - np.array((0x0F, 0x4A, 0x3A))).max() < 12 else 'outro', tuple(int(v) for v in f)))


def igual(a, b):
    p, q = abrir(a), abrir(b); d = np.abs(p - q).max(axis=2); ruins = int((d > 4).sum())
    print(('IGUAL' if ruins <= 20 else 'DIFERENTE') + ' pontos=%d maior=%d' % (ruins, int(d.max())))


def quadros(grav, t0, t1):
    c = av.open(grav)
    try: c.seek(int(max(0, t0 - 3) * 1e6))
    except Exception: pass
    for f in c.decode(video=0):
        t = float(f.pts * f.time_base)
        if t < t0: continue
        if t > t1: break
        yield t, f.to_ndarray(format='rgb24').astype(np.int32)
    c.close()


def gravacao(grav, marcas):
    m = dict((p.split('=')[0], float(p.split('=')[1])) for p in marcas.split(',') if '=' in p)
    im = {}
    for n in ('antes', 'montando', 'na-mesa', 'no-ar'):
        for t, q in quadros(grav, m[n] + .3, m[n] + 2): im[n] = q; break
    dif = lambda a, b: float(np.abs(im[a] - im[b]).mean())
    d1, d2, d3 = dif('antes', 'montando'), dif('antes', 'na-mesa'), dif('antes', 'no-ar')
    print('GRAVACAO montagem=%s (%.2f e %.2f) entrou=%s (%.1f)' % ('igual' if max(d1, d2) < 1.5 else 'MUDOU', d1, d2, 'sim' if d3 > 10 else 'NAO', d3))
    c = av.open(grav); s = c.streams.audio[0]; r = s.rate; pedacos = []; ini = None
    for f in c.decode(s):
        if ini is None: ini = float(f.pts * f.time_base)
        a = f.to_ndarray()
        a = a.reshape(-1, f.layout.nb_channels)[:, 0] if a.shape[0] == 1 else a[0]
        a = a.astype(np.float64) / (2147483648.0 if f.format.name.startswith('s32') else 32768.0 if f.format.name.startswith('s16') else 1.0)
        pedacos.append(a)
    c.close(); som = np.concatenate(pedacos)
    for n in ('som-da-cena', 'som-principal'):
        i = int((m[n] + .5 - (ini or 0)) * r); x = som[i:i + r * 2]; n_ = np.arange(len(x)) / r
        db = []
        for f in (1000, 2500):
            v = 2 * abs((x * np.exp(-2j * np.pi * f * n_)).mean()); db.append(max(-120.0, 20 * np.log10(v + 1e-9)))
        print('SOM %s t1000=%.1f t2500=%.1f' % (n, db[0], db[1]))


def piscar(grav, t0, t1):
    # um ponto longe da Libras (a tela amarela, no canto de cima da direita) tem de ficar igual em todos os quadros
    ruins = 0; n = 0; mudou = 0; antes = None
    for t, q in quadros(grav, t0, t1):
        h, w, _ = q.shape; n += 1
        a = q[int(h * .2):int(h * .3), int(w * .7):int(w * .9)].reshape(-1, 3).mean(axis=0)
        if np.abs(a - np.array((240, 220, 60))).max() > 25: ruins += 1
        b = q[int(h * .57):int(h * .61), int(w * .33):int(w * .37)].reshape(-1, 3).mean(axis=0)
        tem = np.abs(b - np.array((200, 60, 200))).max() < 40
        if antes is not None and tem != antes: mudou += 1
        antes = tem
    print('PISCAR quadros_ruins=%d de %d; a Libras mudou %d vez(es)' % (ruins, n, mudou))


def mover(grav, t0):
    ls = []
    for t, q in quadros(grav, t0 - 1, t0 + 5):
        h, w, _ = q.shape
        # a imagem da camera: laranja e bola branca; mede a largura do laranja na altura do meio dela
        v = perto(q, (240, 130, 20), 40); ys, xs = np.nonzero(v)
        if len(xs) > 500: ls.append((xs.max() - xs.min()) / w)
    if len(ls) < 5: print('MOVER no_meio=0 sem_camera'); return
    meio = sum(1 for x in ls if ls[-1] + .05 < x < ls[0] - .05)
    print('MOVER no_meio=%d de=%.2f para=%.2f quadros=%d' % (meio, ls[0], ls[-1], len(ls)))


a = sys.argv
{'gerar': lambda: gerar(a[2]), 'cena': lambda: cena(a[2]), 'igual': lambda: igual(a[2], a[3]), 'gravacao': lambda: gravacao(a[2], a[3]),
 'piscar': lambda: piscar(a[2], float(a[3]), float(a[4])), 'mover': lambda: mover(a[2], float(a[3]))}[a[1]]()
