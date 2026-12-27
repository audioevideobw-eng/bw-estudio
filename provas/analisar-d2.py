# Prova do D2 (controle da midia na mesa).
#   python analisar-d2.py gerar <video.mp4>          -> video de 40 s: vermelho 0-10, verde 10-20, azul 20-30, branco 30-40; tom de 440 Hz
#   python analisar-d2.py ler <gravacao> nome=seg,... -> confere na gravacao o que saiu de verdade
import sys
from fractions import Fraction
import numpy as np
import av

SR = 48000
# 8 faixas de 20 s, cada uma de uma cor: a cor diz em que trecho do video a imagem esta
CORES = [('R', (255, 0, 0)), ('G', (0, 255, 0)), ('B', (0, 0, 255)), ('W', (255, 255, 255)),
         ('Y', (255, 255, 0)), ('C', (0, 255, 255)), ('M', (255, 0, 255)), ('K', (128, 128, 128))]
FAIXA = 20; TOTAL = FAIXA * len(CORES)

if sys.argv[1] == 'gerar':
    c = av.open(sys.argv[2], 'w'); fps = 30
    v = c.add_stream('libx264', rate=fps); v.width = 640; v.height = 360; v.pix_fmt = 'yuv420p'
    v.codec_context.options = {'preset': 'veryfast', 'crf': '18', 'bf': '0', 'g': str(fps)}
    a = c.add_stream('aac', rate=SR); a.codec_context.layout = 'stereo'; a.codec_context.bit_rate = 192000
    imgs = []
    for _, cor in CORES:
        img = np.zeros((360, 640, 3), dtype=np.uint8); img[:, :] = cor; imgs.append(img)
    for n in range(TOTAL * fps):
        f = av.VideoFrame.from_ndarray(imgs[min(len(CORES) - 1, n // (FAIXA * fps))], format='rgb24'); f.pts = n; f.time_base = Fraction(1, fps)
        for p in v.encode(f): c.mux(p)
    for p in v.encode(None): c.mux(p)
    x = (0.25 * np.sin(2 * np.pi * 440.0 * np.arange(TOTAL * SR) / SR)).astype(np.float32)
    for i in range(0, len(x), 1024):
        ped = x[i:i + 1024]
        if len(ped) < 1024: ped = np.pad(ped, (0, 1024 - len(ped)))
        f = av.AudioFrame.from_ndarray(np.stack([ped, ped]), format='fltp', layout='stereo'); f.sample_rate = SR; f.pts = i; f.time_base = Fraction(1, SR)
        for p in a.encode(f): c.mux(p)
    for p in a.encode(None): c.mux(p)
    c.close(); print('gerado'); sys.exit(0)

grav = sys.argv[2]
T = {p.split('=')[0]: float(p.split('=')[1]) for p in sys.argv[3].split(',') if '=' in p}

def classe(m):
    r, g, b = [int(v) for v in m]
    alto = lambda v: v > 180
    baixo = lambda v: v < 80
    if alto(r) and baixo(g) and baixo(b): return 'R'
    if baixo(r) and alto(g) and baixo(b): return 'G'
    if baixo(r) and baixo(g) and alto(b): return 'B'
    if alto(r) and alto(g) and alto(b): return 'W'
    if alto(r) and alto(g) and baixo(b): return 'Y'
    if baixo(r) and alto(g) and alto(b): return 'C'
    if alto(r) and baixo(g) and alto(b): return 'M'
    if all(105 < v < 150 for v in (r, g, b)) and max(r, g, b) - min(r, g, b) < 12: return 'K'
    return '-'

tv = []; cl = []
c = av.open(grav)
for f in c.decode(video=0):
    if f.pts is None: continue
    q = f.to_ndarray(format='rgb24')[::8, ::8].astype(np.int32); h, w, _ = q.shape
    # o video de prova tem 640 x 360 e fica no canto de cima, a esquerda
    tv.append(float(f.pts * f.time_base)); cl.append(classe(q[h // 16:h // 6, w // 16:w // 6].reshape(-1, 3).mean(axis=0)))
c.close()
tv = np.array(tv)
c = av.open(grav); partes = []
rs = av.AudioResampler(format='flt', layout='mono', rate=SR)
for f in c.decode(audio=0):
    for g in rs.resample(f): partes.append(g.to_ndarray().reshape(-1))
c.close()
x = np.concatenate(partes) if partes else np.zeros(1, dtype=np.float32)

def trecho(t0, t1):
    i0 = int(np.searchsorted(tv, t0)); i1 = int(np.searchsorted(tv, t1)); return cl[i0:max(i1, i0 + 1)]
def primeira(letras, t0, t1):
    i0 = int(np.searchsorted(tv, t0)); i1 = int(np.searchsorted(tv, t1))
    for i in range(i0, min(i1, len(cl))):
        if cl[i] in letras: return float(tv[i]), cl[i]
    return None, None
def db(t0, t1):
    s = x[int(max(0, t0) * SR):int(max(0, t1) * SR)]
    if len(s) < 100: return -120.0
    return float(20 * np.log10(max(1e-6, np.sqrt(np.mean(s.astype(np.float64) ** 2)))))
def salto(t0, t1):
    s = x[int(max(0, t0) * SR):int(max(0, t1) * SR)]
    return float(np.max(np.abs(np.diff(s)))) if len(s) > 2 else 0.0
def diz(ok, nome, detalhe=''):
    print('[%s] %s %s' % ('PASSOU' if ok else 'FALHOU', nome, detalhe))
def f2(v): return '?' if v is None else '%.2f' % v
TODAS = ''.join(l for l, _ in CORES)

print('gravacao: %.1f s de imagem, %.1f s de som' % (tv[-1] if len(tv) else 0, len(x) / SR))
# resumo da imagem: cada troca de cor no canto, com a hora
trocas = []; ant = None
for t, k in zip(tv, cl):
    if k != ant: trocas.append('%s@%.1f' % (k, t)); ant = k
print('cores no canto, na ordem: ' + ' '.join(trocas[:60]))

# B. previa tocando: nada do video chega a gravacao (nem imagem, nem som)
antesDoCorte = set(trecho(T['previaToca'] - 1.0, T['corte'] - 0.2))
diz(not (antesDoCorte & set(TODAS)), 'NA GRAVACAO: tocar, pausar e mover a midia na PREVIA nao poe nenhuma imagem dela no programa', '(visto no canto: %s)' % ''.join(sorted(antesDoCorte)))
somPrevia = db(T['previaToca'] + 0.5, T['corte'] - 0.3)
diz(somPrevia < -60, 'NA GRAVACAO: o som da PREVIA nao vai para a gravacao (abaixo de -60 dB)', '(%.1f dB)' % somPrevia)

# C. corte com marca em 88 s: entra na faixa de 80 a 100 s (amarelo), nunca no comeco (vermelho)
tEnt, corEnt = primeira(TODAS, T['corte'] - 0.2, T['corte'] + 8.0)
diz(corEnt == 'Y', 'NA GRAVACAO: o CORTAR com marca entra no ponto marcado (amarelo, de 80 a 100 s), e nao no comeco', '(entrou %s aos %s s; corte pedido aos %.1f)' % (corEnt, f2(tEnt), T['corte']))
somNoAr = db((tEnt or T['corte']) + 0.5, (tEnt or T['corte']) + 1.5)
diz(somNoAr > -30, 'NA GRAVACAO: no ar, o som do video esta na gravacao', '(%.1f dB)' % somNoAr)

# D. a pausa no ar: acha o silencio na propria gravacao (a hora do clique na prova tem folga de segundos)
g0 = g1 = None
if tEnt:
    passo = 0.05; t = tEnt + 1.0; fim = T['arInicio']
    while t < fim:
        if db(t, t + passo) < -60:
            if g0 is None: g0 = t
            g1 = t + passo
        elif g0 is not None and (t - g1) > 0.3:
            if g1 - g0 >= 1.5: break
            g0 = g1 = None
        t += passo
    if g0 is not None and g1 - g0 < 1.5: g0 = g1 = None
diz(g0 is not None, 'NA GRAVACAO: pausado no ar, o som fica calado (abaixo de -60 dB por mais de 1,5 s)', '(silencio de %s a %s s)' % (f2(g0), f2(g1)))
if g0 is not None:
    parado = set(trecho(g0 + 0.3, g1 - 0.3))
    diz(parado == {'Y'}, 'NA GRAVACAO: pausado no ar, o quadro do video fica parado na tela (a mesma cor o tempo todo)', '(%s)' % ''.join(sorted(parado)))
    normal = salto(g0 - 1.2, g0 - 0.4)
    naPausa = salto(g0 - 0.4, g0 + 0.3); naVolta = salto(g1 - 0.3, g1 + 0.6)
    diz(normal > 0 and naPausa <= normal * 1.5, 'NA GRAVACAO: pausar no ar nao da estalo (maior salto entre amostras ate 1,5 vez o do tom tocando)', '(%.2f vez)' % (naPausa / normal if normal > 0 else 0))
    diz(normal > 0 and naVolta <= normal * 1.5, 'NA GRAVACAO: voltar a tocar nao da estalo', '(%.2f vez)' % (naVolta / normal if normal > 0 else 0))
    # a descida do som: entre o som cheio e o silencio tem de haver uma rampa (nem corte seco, nem demora)
    tC, _ = primeira('C', g1, T['arInicio'])
    tocado = (tC - tEnt - (g1 - g0)) if tC else None
    diz(tocado is not None and abs(tocado - 12.0) <= 1.5, 'NA GRAVACAO: depois da pausa o video continua do mesmo ponto: de 88 s ate 100 s passam perto de 12 s tocando', '(%s s)' % f2(tocado))
else:
    for nome in ('o quadro do video fica parado na tela', 'pausar no ar nao da estalo', 'voltar a tocar nao da estalo', 'depois da pausa o video continua do mesmo ponto'):
        diz(False, 'NA GRAVACAO: ' + nome, '(sem a pausa achada, nao da para medir)')

# E. inicio e ir a um ponto, com repetir
tR, _ = primeira('R', T['arInicio'], T['arInicio'] + 8.0)
diz(tR is not None, 'NA GRAVACAO: Voltar ao inicio no ar mostra o comeco do video (vermelho)', '(%s s depois do pedido)' % f2(tR - T['arInicio'] if tR else None))
tK, _ = primeira('K', T['arVai'], T['arVai'] + 8.0)
diz(tK is not None, 'NA GRAVACAO: ir para 150 s no ar mostra o ultimo trecho (cinza, de 140 a 160 s)', '(%s s depois do pedido)' % f2(tK - T['arVai'] if tK else None))
tR2, _ = primeira('R', (tK or T['arVai']) + 1.0, (tK or T['arVai']) + 16.0)
diz(tK is not None and tR2 is not None and abs((tR2 - tK) - 10.0) <= 2.0, 'NA GRAVACAO: com Repetir, o video volta ao comeco perto de 10 s depois de ir para 150 s', '(%s s)' % f2(tR2 - tK if (tR2 and tK) else None))
print('FIM DA LEITURA')
