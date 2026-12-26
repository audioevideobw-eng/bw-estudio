# Prova 3.12c: le a gravacao e diz, em cada marca, se a placa magenta esta no canto de cima, se a imagem inteira esta preta
# e o nivel do tom de 1 kHz. Uso: python analisar-3.12c.py <gravacao> nome=segundos,nome=segundos,...
import sys
import av
import numpy as np

grav = sys.argv[1]
marcas = [(p.split('=')[0], float(p.split('=')[1])) for p in sys.argv[2].split(',') if '=' in p]
quadros = {}
c = av.open(grav)
alvo = sorted(marcas, key=lambda m: m[1]); i = 0
for f in c.decode(video=0):
    if i >= len(alvo): break
    if f.pts is None: continue
    t = float(f.pts * f.time_base)
    if t >= alvo[i][1] + 0.4:
        quadros[alvo[i][0]] = f.to_ndarray(format='rgb24').astype(np.float64); i += 1
c.close()
c = av.open(grav)
r = av.AudioResampler(format='flt', layout='mono', rate=48000)
som = np.concatenate([g.to_ndarray().reshape(-1) for f in c.decode(audio=0) for g in r.resample(f)] or [np.zeros(1)])
c.close()
for nome, t in marcas:
    q = quadros.get(nome)
    if q is None:
        print('MARCA %s sem_quadro' % nome); continue
    h, w, _ = q.shape
    canto = q[int(h * 0.03):int(h * 0.10), int(w * 0.02):int(w * 0.10)].reshape(-1, 3).mean(axis=0)
    tudo = q.reshape(-1, 3).mean(axis=0); maior = float(q.max())
    placa = canto[0] > 170 and canto[1] < 90 and canto[2] > 170
    preto = maior < 24
    a = int((t + 0.2) * 48000); seg = som[a:a + 24000]
    if len(seg) >= 24000:
        n = np.arange(len(seg)); amp = 2.0 * abs(np.mean(seg * np.hanning(len(seg)) * np.exp(-2j * np.pi * 1000.0 * n / 48000.0))) / 0.5
        nivel = 20 * np.log10(max(amp, 1e-10))
    else:
        nivel = -999.0
    print('MARCA %s aos %.1f s: canto=%s (%.0f,%.0f,%.0f) tudo=%s (media %.0f,%.0f,%.0f; maior %.0f) som=%.1f' % (
        nome, t, 'placa' if placa else 'sem_placa', canto[0], canto[1], canto[2], 'preto' if preto else 'imagem', tudo[0], tudo[1], tudo[2], maior, nivel))
