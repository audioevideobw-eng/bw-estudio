# Gera os videos de prova da 3.6 (so na maquina de prova): tres videos de cor lisa com um tom cada, e um de sincronia.
# Uso: python gerar-videos.py <pasta>
import sys
from fractions import Fraction
import numpy as np
import av

SR = 48000

def gerar(caminho, segundos, fps, quadro_de, som_de, sem_perda=False):
    c = av.open(caminho, 'w')
    v = c.add_stream('libx264', rate=fps); v.width = 640; v.height = 360; v.pix_fmt = 'yuv420p'
    v.codec_context.options = {'preset': 'veryfast', 'crf': '18', 'bf': '0', 'g': str(fps)}
    if sem_perda == 'pcm24':
        # como o MOV das cameras e o "Maior qualidade" do REC: som PCM de 24 bits
        a = c.add_stream('pcm_s24le', rate=SR); a.codec_context.layout = 'stereo'
    elif sem_perda:
        a = c.add_stream('pcm_s16le', rate=SR); a.codec_context.layout = 'stereo'
    else:
        a = c.add_stream('aac', rate=SR); a.codec_context.layout = 'stereo'; a.codec_context.bit_rate = 192000
    total = segundos * fps
    for n in range(total):
        f = av.VideoFrame.from_ndarray(quadro_de(n), format='rgb24'); f.pts = n; f.time_base = Fraction(1, fps)
        for p in v.encode(f): c.mux(p)
    for p in v.encode(None): c.mux(p)
    x = som_de(np.arange(segundos * SR)).astype(np.float32)
    passo = 4096 if sem_perda == 'pcm24' else 1024   # o PCM 24 vai gravado em pedacos grandes, como o WAV
    for i in range(0, len(x), passo):
        ped = x[i:i + passo]
        # so o AAC precisa do ultimo pedaco completo. Com PCM, completar deixava o som mais comprido que a imagem (10,7 ou
        # 32 ms) e, repetindo, a diferenca andava esse tanto a cada volta: o proprio video abria a faixa da medida.
        if len(ped) < passo and not sem_perda: ped = np.pad(ped, (0, passo - len(ped)))
        if sem_perda == 'pcm24':
            inteiro = (np.stack([ped, ped], axis=1) * 2147483000.0).astype(np.int32).reshape(1, -1)
            f = av.AudioFrame.from_ndarray(inteiro, format='s32', layout='stereo')
        elif sem_perda:
            inteiro = (np.stack([ped, ped], axis=1) * 32767.0).astype(np.int16).reshape(1, -1)
            f = av.AudioFrame.from_ndarray(inteiro, format='s16', layout='stereo')
        else:
            f = av.AudioFrame.from_ndarray(np.stack([ped, ped]), format='fltp', layout='stereo')
        f.sample_rate = SR; f.pts = i; f.time_base = Fraction(1, SR)
        for p in a.encode(f): c.mux(p)
    for p in a.encode(None): c.mux(p)
    c.close()

def liso(cor):
    img = np.zeros((360, 640, 3), dtype=np.uint8); img[:, :] = cor
    return lambda n: img

def tom(f): return lambda i: 0.25 * np.sin(2 * np.pi * f * i / SR)

pasta = sys.argv[1]
gerar(pasta + '/video-1-vermelho.mp4', 6, 30, liso((255, 0, 0)), tom(440))
gerar(pasta + '/video-2-azul.mp4', 6, 30, liso((0, 0, 255)), tom(1000))
gerar(pasta + '/video-3-branco.mp4', 12, 30, liso((255, 255, 255)), tom(2500))

# sincronia: a cada segundo, um quadro branco (os outros pretos) e, no MESMO instante, um bip de 1 kHz de 20 ms
def clarao(fps):
    branco = np.full((360, 640, 3), 255, dtype=np.uint8); preto = np.zeros((360, 640, 3), dtype=np.uint8)
    return lambda n: branco if (n % fps) == 0 and n > 0 else preto
def bip(i):
    dentro = ((i % SR) < 960) & (i >= SR)
    return np.where(dentro, 0.5 * np.sin(2 * np.pi * 1000 * i / SR), 0.0)
# som sem perda (PCM em MKV), para o bip nao ganhar atraso de codificador
gerar(pasta + '/sincronia-30.mkv', 12, 30, clarao(30), bip, True)
gerar(pasta + '/sincronia-60.mkv', 12, 60, clarao(60), bip, True)
# 80 s sem repetir: para ver se a diferenca entre som e imagem cresce com o tempo (prova 3.14)
if len(sys.argv) > 2 and sys.argv[2] == 'longa':
    gerar(pasta + '/sincronia-30-longa.mkv', int(sys.argv[3]) if len(sys.argv) > 3 else 80, 30, clarao(30), bip, True)
    # o mesmo clarao e bip em MOV com PCM 24 e em MP4 com AAC (pedido do lider, 26/12 14h05)
    gerar(pasta + '/sincronia-30-pcm24.mov', 12, 30, clarao(30), bip, 'pcm24')
    gerar(pasta + '/sincronia-30-aac.mp4', 12, 30, clarao(30), bip, False)
    # o MOV e lido em blocos de 1024 amostras seja como for gravado; o MKV guarda o bloco grande (85 ms), como o WAV
    gerar(pasta + '/sincronia-30-pcm24-bloco-grande.mkv', 12, 30, clarao(30), bip, 'pcm24')
print('videos gerados')
