# Gera os arquivos de prova da 3.7 (so na maquina de prova): uma vinheta com transparencia e um tom.
# Uso: python gerar-vinheta.py <pasta>
# Vinheta: 2 s, 30 quadros por segundo, 1280x720 (o tamanho da tela da prova), PNG dentro de MOV (guarda a transparencia).
# Metade esquerda verde opaca o tempo todo; metade direita transparente: por ela se ve a cena de baixo trocar.
import sys, wave
from fractions import Fraction
import numpy as np
import av

pasta = sys.argv[1]
c = av.open(pasta + '/vinheta.mov', 'w')
v = c.add_stream('png', rate=30); v.width = 1280; v.height = 720; v.pix_fmt = 'rgba'
img = np.zeros((720, 1280, 4), dtype=np.uint8)
img[:, :640] = (0, 255, 0, 255)
for n in range(60):
    f = av.VideoFrame.from_ndarray(img, format='rgba'); f.pts = n; f.time_base = Fraction(1, 30)
    for p in v.encode(f): c.mux(p)
for p in v.encode(None): c.mux(p)
c.close()

SR = 48000
i = np.arange(SR * 2)
x = (0.25 * np.sin(2 * np.pi * 1000 * i / SR) * 32767).astype(np.int16)
with wave.open(pasta + '/tom-1000.wav', 'wb') as w:
    w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR)
    w.writeframes(np.stack([x, x], axis=1).tobytes())
print('vinheta e tom gerados')
