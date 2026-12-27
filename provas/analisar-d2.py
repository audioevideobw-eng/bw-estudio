# Prova do D2 (controle da midia na mesa).
#   python analisar-d2.py gerar <video.mp4>          -> video de 40 s: vermelho 0-10, verde 10-20, azul 20-30, branco 30-40; tom de 440 Hz
#   python analisar-d2.py ler <gravacao> nome=seg,... -> confere na gravacao o que saiu de verdade
import sys
from fractions import Fraction
import numpy as np
import av

SR = 48000
CORES = [('R', (255, 0, 0)), ('G', (0, 255, 0)), ('B', (0, 0, 255)), ('W', (255, 255, 255))]

if sys.argv[1] == 'gerar':
    c = av.open(sys.argv[2], 'w'); fps = 30
    v = c.add_stream('libx264', rate=fps); v.width = 640; v.height = 360; v.pix_fmt = 'yuv420p'
    v.codec_context.options = {'preset': 'veryfast', 'crf': '18', 'bf': '0', 'g': str(fps)}
    a = c.add_stream('aac', rate=SR); a.codec_context.layout = 'stereo'; a.codec_context.bit_rate = 192000
    imgs = []
    for _, cor in CORES:
        img = np.zeros((360, 640, 3), dtype=np.uint8); img[:, :] = cor; imgs.append(img)
    for n in range(40 * fps):
        f = av.VideoFrame.from_ndarray(imgs[min(3, n // (10 * fps))], format='rgb24'); f.pts = n; f.time_base = Fraction(1, fps)
        for p in v.encode(f): c.mux(p)
    for p in v.encode(None): c.mux(p)
    x = (0.25 * np.sin(2 * np.pi * 440.0 * np.arange(40 * SR) / SR)).astype(np.float32)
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
    r, g, b = m
    if r > 170 and g < 80 and b < 80: return 'R'
    if g > 170 and r < 80 and b < 80: return 'G'
    if b > 170 and r < 80 and g < 80: return 'B'
    if r > 200 and g > 200 and b > 200: return 'W'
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

def em(t):
    i = int(np.searchsorted(tv, t)); return cl[min(max(i, 0), len(cl) - 1)]
def trecho(t0, t1):
    i0 = int(np.searchsorted(tv, t0)); i1 = int(np.searchsorted(tv, t1)); return cl[i0:max(i1, i0 + 1)]
def primeira(letra, t0, t1):
    i0 = int(np.searchsorted(tv, t0)); i1 = int(np.searchsorted(tv, t1))
    for i in range(i0, min(i1, len(cl))):
        if cl[i] == letra: return float(tv[i])
    return None
def db(t0, t1):
    s = x[int(max(0, t0) * SR):int(max(0, t1) * SR)]
    if len(s) < 100: return -120.0
    return float(20 * np.log10(max(1e-6, np.sqrt(np.mean(s.astype(np.float64) ** 2)))))
def salto(t0, t1):
    s = x[int(max(0, t0) * SR):int(max(0, t1) * SR)]
    return float(np.max(np.abs(np.diff(s)))) if len(s) > 2 else 0.0
def diz(ok, nome, detalhe=''):
    print('[%s] %s %s' % ('PASSOU' if ok else 'FALHOU', nome, detalhe))

print('gravacao: %.1f s de imagem, %.1f s de som' % (tv[-1] if len(tv) else 0, len(x) / SR))
# B. previa tocando: nada muda no programa
a, b = em(T['previaToca'] - 1.0), em(T['previaToca'] + 2.5)
diz(a == b and 'R' not in trecho(T['previaToca'] + 0.3, T['corte'] - 0.3) , 'NA GRAVACAO: tocar a midia na PREVIA nao muda a imagem do programa', '(antes %s; durante %s)' % (a, b))
somPrevia = db(T['previaToca'] + 0.5, T['previaPausa'] - 0.2)
diz(somPrevia < -60, 'NA GRAVACAO: o som da PREVIA nao vai para a gravacao (abaixo de -60 dB)', '(%.1f dB)' % somPrevia)
# C. corte com marca: entra azul (20 a 30 s), nunca vermelho; branco perto de 5 s depois (descontada a pausa)
pausa = T['arVolta'] - T['arPausa']
tB = primeira('B', T['corte'] - 0.5, T['corte'] + 2.0)
tW = primeira('W', T['corte'], T['arInicio'])
semComeco = 'R' not in trecho(T['corte'] - 0.2, T['arPausa']) and 'G' not in trecho(T['corte'] - 0.2, T['arPausa'])
diz(tB is not None and semComeco, 'NA GRAVACAO: o CORTAR com marca entra no ponto marcado (azul, de 20 a 30 s), sem passar pelo comeco', '(azul aos %s s da gravacao; corte pedido aos %.1f)' % ('%.2f' % tB if tB else '?', T['corte']))
tocado = (tW - tB - pausa) if (tW and tB) else None
diz(tocado is not None and abs(tocado - 5.0) <= 1.5, 'NA GRAVACAO: do ponto marcado (25 s) ate o branco (30 s) passam perto de 5 s de video tocando, descontada a pausa', '(%s s)' % ('%.2f' % tocado if tocado is not None else '?'))
somNoAr = db(T['corte'] + 1.0, T['corte'] + 2.5)
diz(somNoAr > -30, 'NA GRAVACAO: no ar, o som do video esta na gravacao', '(%.1f dB)' % somNoAr)
# D. pausa no ar: quadro parado, som calado, sem estalo
parado = set(trecho(T['arPausa'] + 0.6, T['arVolta'] - 0.2))
diz(len(parado) == 1 and '-' not in parado, 'NA GRAVACAO: pausado no ar, o quadro fica parado na tela (mesma cor o tempo todo)', '(%s)' % ''.join(sorted(parado)))
somPausa = db(T['arPausa'] + 0.8, T['arVolta'] - 0.2)
diz(somPausa < -60, 'NA GRAVACAO: pausado no ar, o som fica calado (abaixo de -60 dB)', '(%.1f dB)' % somPausa)
normal = salto(T['arPausa'] - 1.2, T['arPausa'] - 0.3)
naPausa = salto(T['arPausa'] - 0.2, T['arPausa'] + 0.8)
naVolta = salto(T['arVolta'] - 0.2, T['arVolta'] + 1.0)
diz(normal > 0 and naPausa <= normal * 1.5, 'NA GRAVACAO: pausar no ar nao da estalo (maior salto entre amostras ate 1,5 vez o do tom tocando)', '(%.2f vez)' % (naPausa / normal if normal > 0 else 0))
diz(normal > 0 and naVolta <= normal * 1.5, 'NA GRAVACAO: voltar a tocar nao da estalo', '(%.2f vez)' % (naVolta / normal if normal > 0 else 0))
# E. inicio e ir a um ponto, com repetir
tR = primeira('R', T['arInicio'], T['arInicio'] + 2.5)
diz(tR is not None, 'NA GRAVACAO: Voltar ao inicio no ar mostra o comeco do video (vermelho)', '(%s s depois)' % ('%.2f' % (tR - T['arInicio']) if tR else '?'))
tW2 = primeira('W', T['arVai'], T['arVai'] + 2.5)
diz(tW2 is not None, 'NA GRAVACAO: ir para 35 s no ar mostra o trecho branco (30 a 40 s)', '(%s s depois)' % ('%.2f' % (tW2 - T['arVai']) if tW2 else '?'))
tR2 = primeira('R', T['arVai'] + 2.0, T['arVai'] + 9.0)
diz(tR2 is not None and abs((tR2 - T['arVai']) - 5.0) <= 1.8, 'NA GRAVACAO: com Repetir, o video volta ao comeco perto de 5 s depois de ir para 35 s', '(%s s)' % ('%.2f' % (tR2 - T['arVai']) if tR2 else '?'))
print('FIM DA LEITURA')
