# Prova do MULT REC: preparar evento.json claroes.mp4 voz.wav | rec arquivo | trechos pasta | inteiros pasta
import sys, os, json, copy, wave
import av, numpy as np
def confere(nome, ok, det=''): print('[%s] %s %s' % ('PASSOU' if ok else 'FALHOU', nome, det))
def abre(arq):
    """quadros (instante, claridade) e som (instante do comeco, amostras) de cada faixa"""
    im, sons = [], {}
    with av.open(arq) as c:
        for f in c.streams.audio: sons[f.index] = [None, []]
        for pac in c.demux():
            for q in pac.decode():
                if isinstance(q, av.VideoFrame):
                    a = q.to_ndarray(format='gray'); im.append((float(q.pts * q.time_base), float(a[::16, ::16].mean())))
                else:
                    s = sons[pac.stream.index]
                    if s[0] is None: s[0] = float(q.pts * q.time_base)
                    a = q.to_ndarray(); a = a.astype(np.float64) / (1 if a.dtype.kind == 'f' else 2.0 ** (8 * a.dtype.itemsize - 1))
                    s[1].append(a.reshape(-1, q.layout.nb_channels).mean(1) if not q.format.is_planar else a.mean(0)); s.append(q.sample_rate) if len(s) == 2 else None
    return im, [(s[0], np.concatenate(s[1]) if s[1] else np.zeros(0), s[2] if len(s) > 2 else 48000) for s in sons.values()]
def bipes(som):
    """comeco de cada bipe de 1 kHz (o tom de 440 Hz da Voz do palco fica de fora)"""
    t0, x, taxa = som
    if len(x) < 2000: return []
    n = int(taxa * 0.02); w = np.hanning(n); w /= w.sum()   # 20 ms de Hann: zero em 440 Hz de distancia para cima
    e = 2 * np.abs(np.convolve(x * np.exp(-2j * np.pi * 1000 * np.arange(len(x)) / taxa), w, 'same')); lim = max(0.02, np.percentile(e, 99) / 2)
    i = np.flatnonzero(e > lim)
    if not len(i): return []
    return [t0 + i[0] / taxa] + [t0 + i[k] / taxa for k in range(1, len(i)) if i[k] - i[k - 1] > taxa // 2]
def folga(im, som):
    """som menos imagem, em ms, em cada clarao que tem bipe perto"""
    s = bipes(som); return [d for d in (min((x - y for x in s), key=abs) * 1000 for y in claroes(im)[1:]) if abs(d) < 500] if s else []
def claroes(im): return [im[k][0] for k in range(1, len(im)) if im[k][1] > 120 >= im[k - 1][1]]
def onde(im):
    p = [t for t, _ in im]; q = np.median(np.diff(p)); return ' '.join('%.3f(+%.0f ms)' % (p[i], (p[i + 1] - p[i]) * 1000) for i in range(len(p) - 1) if p[i + 1] - p[i] > q * 1.5)
def buracos(im):
    p = [t for t, _ in im]; d = np.diff(p); q = np.median(d) if len(d) else 0
    return int((d > q * 1.5).sum()), q
if sys.argv[1] == 'preparar':
    n, taxa = 240, 48000
    with av.open(sys.argv[3], 'w') as c:
        v = c.add_stream('libx264', rate=30); v.width, v.height, v.pix_fmt = 1280, 720, 'yuv420p'
        a = c.add_stream('aac', rate=taxa); a.layout = 'stereo'
        esc, cla = np.zeros((720, 1280, 3), np.uint8), np.full((720, 1280, 3), 235, np.uint8)
        t = np.arange(taxa * n) / taxa; x = np.where(t % 1 < 0.1, 0.4 * np.sin(2 * np.pi * 1000 * t), 0).astype(np.float32)
        for i in range(n * 30):
            for p in v.encode(av.VideoFrame.from_ndarray(cla if i % 30 < 3 else esc, format='rgb24')): c.mux(p)
            if i % 30 == 0:
                for k in range(i // 30 * taxa, (i // 30 + 1) * taxa, 1000):
                    f = av.AudioFrame.from_ndarray(np.stack([x[k:k + 1000]] * 2).copy(), format='fltp', layout='stereo'); f.sample_rate = taxa; f.pts = k
                    for p in a.encode(f): c.mux(p)
        for s in (v, a):
            for p in s.encode(): c.mux(p)
    y = (0.3 * np.sin(2 * np.pi * 440 * t) * 32767).astype('<i2')
    w = wave.open(sys.argv[4], 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(taxa); w.writeframes(np.column_stack([y, y]).tobytes()); w.close()
    d = json.load(open(sys.argv[2], encoding='utf-8'))
    cor = next(s for s in d['sources'] if s['id'] == 'color_source')
    def midia(nome, arq, repete=True):
        m = copy.deepcopy(cor); m.pop('uuid', None)
        m.update(id='ffmpeg_source', versioned_id='ffmpeg_source', name=nome, mixers=255, settings={'is_local_file': True, 'local_file': arq.replace('\\', '/'), 'close_when_inactive': False, 'restart_on_activate': False, 'looping': repete}); return m
    m = midia('Claroes (entrada)', sys.argv[3])
    cena = copy.deepcopy(next(s for s in d['sources'] if s['id'] == 'scene' and s['name'] == 'Plateia')); cena.pop('uuid', None)
    cena['name'] = 'Claroes'; cena['private_settings'] = {'bw_fonte_tipo': 'ffmpeg_source', 'bw_fonte_entrada': m['name'], 'bw_mesa': True}
    it = cena['settings']['items'][0]; it['name'] = m['name']; it.pop('source_uuid', None); it['bounds_type'] = 2; it['bounds'] = {'x': 1280.0, 'y': 720.0}
    d['sources'] += [m, cena]; d['scene_order'].append({'name': 'Claroes'})
    d['AuxAudioDevice1'] = midia('Voz do palco', sys.argv[4])   # o canal de som onde moram a interface e o microfone
    json.dump(d, open(sys.argv[2], 'w', encoding='utf-8'), ensure_ascii=False)
elif sys.argv[1] == 'controle':
    im, sons = abre(sys.argv[2]); print('  controle, REC sozinho: %.1f s, %d buracos na linha do tempo: %s' % (im[-1][0] - im[0][0], buracos(im)[0], onde(im)))
elif sys.argv[1] == 'rec':
    im, sons = abre(sys.argv[2]); b, q = buracos(im[:-1]); dur = im[-1][0] - im[0][0]
    c = claroes(im); d = np.diff(c)
    confere('o REC abriu inteiro, sem parar', dur > 55, '(%.1f s, %d quadros)' % (dur, len(im)))
    confere('o REC nao perdeu quadro na linha do tempo', b == 0, '(%d buracos: %s)' % (b, onde(im[:-1])))
    confere('a imagem do REC andou sem falha: um clarao por segundo do comeco ao fim', len(c) >= int(dur) - 2 and (abs(d - 1) < 0.075).all(), '(%d claroes; intervalo de %.3f a %.3f s)' % (len(c), d.min(), d.max()))
    s = bipes(sons[0]); f = folga(im, sons[0])
    confere('o som do REC andou sem falha: um bipe por segundo', len(s) >= int(dur) - 2, '(%d bipes)' % len(s))
    print('  REFERENCIA, o REC: som menos imagem de %.0f a %.0f ms, media %.0f' % (min(f), max(f), np.mean(f)))
    json.dump(float(np.mean(f)), open(os.path.join(os.path.dirname(sys.argv[2]), 'folga.json'), 'w'))
elif sys.argv[1] in ('trechos', 'inteiros'):
    pasta = sys.argv[2]; rod = {}
    for nome in sorted(os.listdir(pasta)):
        arq = os.path.join(pasta, nome)
        try: im, sons = abre(arq)
        except Exception as e: confere('abre inteiro: ' + nome, False, str(e)[:100]); continue
        ds = [len(x) / t for _, x, t in sons]
        if nome.endswith('.wav'):
            x = sons[0][1]; pico = np.abs(x).max() if len(x) else 0
            f = np.fft.rfft(x[:48000 * 4] * np.hanning(min(len(x), 48000 * 4))) if len(x) else [0]; hz = np.argmax(np.abs(f)) * 48000 / max(1, min(len(x), 48000 * 4))
            # tom puro: qualquer buraco ou estalo aparece como sobra depois de tirar o tom
            t = np.arange(len(x)) / 48000; A = np.column_stack([np.sin(2 * np.pi * 440 * t), np.cos(2 * np.pi * 440 * t)]); r = x - A @ np.linalg.lstsq(A, x, rcond=None)[0] if len(x) else x
            ruim = np.flatnonzero(np.abs(r) > 0.02)
            confere('abre inteiro: ' + nome, len(x) > 24000, '(%.2f s, pico %.3f, %.0f Hz, sobra %.4f%s)' % (ds[0], pico, hz, np.abs(r).max() if len(r) else 9, ', de %.3f a %.3f s' % (ruim[0] / 48000, ruim[-1] / 48000) if len(ruim) else ''))
            confere('WAV no volume original e sem buraco nem estalo: ' + nome, abs(pico - 0.3) < 0.02 and abs(hz - 440) < 2 and (len(ruim) == 0 or ruim[-1] < 48000 * 0.12))   # ate 0,12 s no comeco: o primeiro pedaco de som ainda nao tinha chegado
            rod.setdefault(nome[:8], []).append(ds[0]); continue
        b, q = buracos(im[:-1]); dur = im[-1][0]   # o ultimo quadro fecha o arquivo: a mesma folga existe no REC sozinho
        if b or buracos(im)[0]: print('  folga na linha do tempo (de %.3f s): %s' % (im[-1][0], onde(im)))
        dur = im[-1][0] - im[0][0] + q
        confere('abre inteiro: ' + nome, len(im) > 25 and len(sons) == 2, '(%.2f s de imagem, %d quadros, %d buracos; som %s s)' % (dur, len(im), b, ' e '.join('%.2f' % x for x in ds)))
        confere('sem quadro perdido, e som e imagem do mesmo tamanho: ' + nome, b == 0 and abs(ds[0] - dur) < 0.15, '')
        rod.setdefault(nome[:8], []).append(dur)
        if 'Claroes' in nome:
            ref = json.load(open(sys.argv[3])) if len(sys.argv) > 3 else 0.0
            b1, b2 = bipes(sons[0]), bipes(sons[1]); d = [min((x - y for x in b1), key=abs) * 1000 for y in b2] if b1 else []
            confere('o som original esta no mesmo lugar do som do REC: ' + nome, len(d) >= int(dur) - 3 and abs(d[0]) < 3 and max(map(abs, d)) < 45, '(%d bipes; faixa 1 menos faixa 2 de %.1f a %.1f ms)' % (len(d), min(d or [9999]), max(d or [9999])))
            if d and max(d) - min(d) > 3: print('  (o REC escorregou no meio, e o som original seguiu reto: %s)' % ' '.join('%.0f' % v for v in d))
            f = folga(im, sons[0])
            confere('som e imagem juntos (tolerancia da TV: de -40 a +60 ms, na media): ' + nome, len(f) >= int(dur) - 3 and -40 <= np.mean(f) <= 60, '(%d claroes; som menos imagem de %.0f a %.0f ms, media %.0f; no REC %.0f)' % (len(f), min(f or [9999]), max(f or [9999]), np.mean(f or [9999]), ref))
    if sys.argv[1] == 'trechos':
        for r, l in rod.items(): confere('os tres arquivos da rodada %s tem o mesmo tamanho' % r, len(l) == 3 and max(l) - min(l) < 0.8, '(%s s)' % ', '.join('%.2f' % x for x in l))
