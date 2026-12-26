# Gera as midias de prova da 3.12b (so na maquina de prova).
# Uso: python gerar-midias.py <pasta>
import sys, wave
from fractions import Fraction
import numpy as np
import av

SR = 48000

def video(caminho, segundos, cor, preto_ate=0.0, fps=30, freq=440):
    c = av.open(caminho, 'w')
    v = c.add_stream('libx264', rate=fps); v.codec_context.width = 640; v.codec_context.height = 360; v.codec_context.pix_fmt = 'yuv420p'
    v.codec_context.options = {'preset': 'veryfast', 'crf': '20', 'bf': '0', 'g': str(fps // 2)}
    a = c.add_stream('aac', rate=SR); a.codec_context.layout = 'stereo'; a.codec_context.bit_rate = 128000
    liso = np.zeros((360, 640, 3), dtype=np.uint8); liso[:, :] = cor
    preto = np.zeros((360, 640, 3), dtype=np.uint8)
    for n in range(int(segundos * fps)):
        f = av.VideoFrame.from_ndarray(preto if n < preto_ate * fps else liso, format='rgb24'); f.pts = n; f.time_base = Fraction(1, fps)
        for p in v.encode(f): c.mux(p)
    for p in v.encode(None): c.mux(p)
    i = np.arange(int(segundos * SR)); x = (0.2 * np.sin(2 * np.pi * freq * i / SR)).astype(np.float32)
    for k in range(0, len(x), 1024):
        ped = x[k:k + 1024]
        if len(ped) < 1024: ped = np.pad(ped, (0, 1024 - len(ped)))
        f = av.AudioFrame.from_ndarray(np.stack([ped, ped]), format='fltp', layout='stereo'); f.sample_rate = SR; f.pts = k; f.time_base = Fraction(1, SR)
        for p in a.encode(f): c.mux(p)
    for p in a.encode(None): c.mux(p)
    c.close()

pasta = sys.argv[1]
# comeca com 4 s de preto (10% e 30% caem no preto): a capa tem de vir de mais adiante, verde
video(pasta + '/clipe-a.mp4', 8, (0, 200, 0), preto_ate=4.0)
video(pasta + '/clipe-b.mp4', 24, (220, 0, 0), freq=1000)   # comprido: a prova leva alguns segundos para olhar a tela
video(pasta + '/clipe-c.mp4', 6, (0, 0, 220), freq=600)
video(pasta + '/clipe-d.mp4', 6, (230, 230, 230), freq=800)
video(pasta + '/clipe-e.mp4', 6, (220, 220, 0), freq=900)
# imagem (magenta) pelo proprio codificador de video nao serve: PNG escrito a mao
import zlib, struct
def png(caminho, w, h, cor):
    linha = b'\x00' + bytes(cor) * w
    dados = zlib.compress(linha * h, 6)
    def bloco(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(caminho, 'wb').write(b'\x89PNG\r\n\x1a\n' + bloco(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + bloco(b'IDAT', dados) + bloco(b'IEND', b''))
png(pasta + '/foto.png', 640, 360, (220, 0, 220))
i = np.arange(5 * SR); s = (0.2 * np.sin(2 * np.pi * 700 * i / SR) * 32767).astype(np.int16)
w = wave.open(pasta + '/som.wav', 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR); w.writeframes(np.stack([s, s], axis=1).tobytes()); w.close()
open(pasta + '/texto.xyz', 'w').write('isto nao e midia')
print('midias geradas')
