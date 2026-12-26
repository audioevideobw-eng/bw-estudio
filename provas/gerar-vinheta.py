# Gera os arquivos de prova da 3.7 (so na maquina de prova).
# Uso: python gerar-vinheta.py <pasta> [pisca]
# Sem o segundo argumento: a vinheta e o tom. Com "pisca": so o video que troca de cor a cada segundo.
# Vinheta: 2 s, 30 quadros por segundo, 1280x720 (o tamanho da tela da prova), PNG dentro de MOV (guarda a transparencia),
# com um tom de 2500 Hz. Metade esquerda verde opaca o tempo todo; metade direita transparente: por ela se ve a cena
# de baixo trocar.
import sys, wave
from fractions import Fraction
import numpy as np
import av

SR = 48000
pasta = sys.argv[1]
so_pisca = len(sys.argv) > 2 and sys.argv[2] == 'pisca'

def som(c, a, segundos, hz):
    # a trilha de som tem de ser criada ANTES do primeiro quadro ir para o arquivo
    i = np.arange(SR * segundos)
    x = (0.25 * np.sin(2 * np.pi * hz * i / SR) * 32767).astype(np.int16)
    for k in range(0, len(x), 1024):
        ped = x[k:k + 1024]
        f = av.AudioFrame.from_ndarray(np.stack([ped, ped], axis=1).reshape(1, -1), format='s16', layout='stereo')
        f.sample_rate = SR; f.pts = k; f.time_base = Fraction(1, SR)
        for p in a.encode(f): c.mux(p)
    for p in a.encode(None): c.mux(p)

if so_pisca:
    # 10 s: vermelho e azul, um segundo cada, com um tom de 2500 Hz
    c = av.open(pasta + '/pisca.mp4', 'w')
    v = c.add_stream('libx264', rate=30); v.width = 640; v.height = 360; v.pix_fmt = 'yuv420p'
    v.codec_context.options = {'preset': 'veryfast', 'crf': '18', 'bf': '0', 'g': '30'}
    a = c.add_stream('aac', rate=SR); a.codec_context.layout = 'stereo'
    verm = np.zeros((360, 640, 3), dtype=np.uint8); verm[:, :] = (255, 0, 0)
    azul = np.zeros((360, 640, 3), dtype=np.uint8); azul[:, :] = (0, 0, 255)
    for n in range(300):
        f = av.VideoFrame.from_ndarray(verm if (n // 30) % 2 == 0 else azul, format='rgb24'); f.pts = n; f.time_base = Fraction(1, 30)
        for p in v.encode(f): c.mux(p)
    for p in v.encode(None): c.mux(p)
    i = np.arange(SR * 10); x = (0.25 * np.sin(2 * np.pi * 2500 * i / SR)).astype(np.float32)
    for k in range(0, len(x), 1024):
        ped = x[k:k + 1024]
        if len(ped) < 1024: ped = np.pad(ped, (0, 1024 - len(ped)))
        f = av.AudioFrame.from_ndarray(np.stack([ped, ped]), format='fltp', layout='stereo'); f.sample_rate = SR; f.pts = k; f.time_base = Fraction(1, SR)
        for p in a.encode(f): c.mux(p)
    for p in a.encode(None): c.mux(p)
    c.close()
    print('pisca gerado'); sys.exit(0)

c = av.open(pasta + '/vinheta.mov', 'w')
v = c.add_stream('png', rate=30); v.width = 1280; v.height = 720; v.pix_fmt = 'rgba'
a = c.add_stream('pcm_s16le', rate=SR); a.codec_context.layout = 'stereo'
img = np.zeros((720, 1280, 4), dtype=np.uint8)
img[:, :640] = (0, 255, 0, 255)
for n in range(60):
    f = av.VideoFrame.from_ndarray(img, format='rgba'); f.pts = n; f.time_base = Fraction(1, 30)
    for p in v.encode(f): c.mux(p)
for p in v.encode(None): c.mux(p)
som(c, a, 2, 2500)
c.close()

# tom de 1 kHz comprido (2 minutos): toca em laco, e a emenda do laco nao pode cair dentro de uma medida
i = np.arange(SR * 120)
x = (0.25 * np.sin(2 * np.pi * 1000 * i / SR) * 32767).astype(np.int16)
with wave.open(pasta + '/tom-1000.wav', 'wb') as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
    w.writeframes(x.tobytes())
print('vinheta e tom gerados')
