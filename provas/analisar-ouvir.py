# Prova Ouvir: gera os tons e le o arquivo do Fone (f32 estereo) em cada trecho, e a gravacao.
import sys, os, wave, numpy as np
SR = 48000; TOM = {'A': 800.0, 'B': 1400.0, 'V': 500.0}
def nivel(x, f):
    if len(x) < 4800: return -200.0
    t = np.arange(len(x)) / SR
    a = 2 * abs(np.mean(x * np.hanning(len(x)) * np.exp(-2j * np.pi * f * t))) / 0.5
    return 20 * np.log10(max(a, 1e-10))
def diz(nome, x):
    n = {k: nivel(x, f) for k, f in TOM.items()}
    fala = lambda v: 'sim' if v > -30 else ('nao' if v < -55 else 'meio')
    print(nome, ' '.join(f'{k}={fala(v)}' for k, v in n.items()), ' '.join(f'{k}:{v:.0f}dB' for k, v in n.items()), f'{len(x) / SR:.1f}s')
if sys.argv[1] == 'gerar':
    for k in 'AB':
        s = (0.25 * np.sin(2 * np.pi * TOM[k] * np.arange(SR * 5) / SR) * 32767).astype(np.int16)
        w = wave.open(os.path.join(sys.argv[2], f'tom{k}.wav'), 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR); w.writeframes(np.repeat(s, 2).tobytes()); w.close()
else:
    fone = np.fromfile(sys.argv[2], np.float32); fone = fone[:len(fone) // 2 * 2].reshape(-1, 2).mean(axis=1).astype(np.float64)
    for t in sys.argv[4].split(','):
        nome, faixa = t.split('='); a, b = (int(v) // 8 for v in faixa.split('-')); diz(nome, fone[a:b])
    import av
    c = av.open(sys.argv[3]); r = av.AudioResampler(format='fltp', layout='stereo', rate=SR); p = []
    for q in c.decode(audio=0):
        for f in r.resample(q): p.append(f.to_ndarray().mean(axis=0))
    x = np.concatenate(p).astype(np.float64); diz('gravacao', x[SR:-SR])
