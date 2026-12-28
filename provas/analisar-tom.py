# Controle do Tom A: o arquivo gravado tem dois tons o tempo todo (440 Hz e 1000 Hz). Diz se algum deles cai, quando e por quanto tempo.
#   python analisar-tom.py <gravacao>
# Limite (o da prova da noite): mudanca de mais de 1 dB num quarto de segundo. A linha que comeca com TOM e o resumo.
import sys
import numpy as np
import av
SR = 48000
partes = []
with av.open(sys.argv[1]) as c:
    a = c.streams.audio[0]
    r = av.AudioResampler(format='flt', layout='mono', rate=SR)
    for q in c.decode(a):
        for o in r.resample(q):
            partes.append(o.to_ndarray().reshape(-1))
x = np.concatenate(partes) if partes else np.zeros(SR, dtype=np.float32)
dur = len(x) / SR
def nivel(f, i0, n):
    s = x[i0:i0 + n]
    if len(s) < n: return None
    t = np.arange(n) / SR
    j = np.hanning(n)
    v = 2.0 * abs(np.sum(s * j * np.exp(-2j * np.pi * f * t))) / np.sum(j)
    return 20.0 * np.log10(max(v, 1e-9))
# quartos de segundo, como na prova da noite (do segundo 1 ate meio segundo antes do fim)
q = int(0.25 * SR)
ts = np.arange(1.0, dur - 0.5, 0.25)
a4 = np.array([nivel(440.0, int(t * SR), q) for t in ts]); b1 = np.array([nivel(1000.0, int(t * SR), q) for t in ts])
base4, base1 = float(np.median(a4)), float(np.median(b1))
caiu4 = float(a4.max() - a4.min()) > 1.0; caiu1 = float(b1.max() - b1.min()) > 1.0
i = int(np.argmin(a4)); t4 = float(ts[i])
# em janelas de 20 ms, quanto tempo o 440 Hz ficou 6 dB ou mais abaixo, em volta do pior ponto
n20 = int(0.02 * SR); passo = int(0.005 * SR)
i0 = max(int((t4 - 0.3) * SR), 0); i1 = min(int((t4 + 0.55) * SR), len(x) - n20)
fino = [(k / SR, nivel(440.0, k, n20), nivel(1000.0, k, n20)) for k in range(i0, i1, passo)]
baixo = [t for t, v4, v1 in fino if v4 is not None and v4 < base4 - 6.0]
dur_ms = (max(baixo) - min(baixo)) * 1000.0 + 20.0 if baixo else 0.0
pior1 = min((v1 for t, v4, v1 in fino if v1 is not None), default=base1)
salto = float(np.max(np.abs(np.diff(x[i0:i1 + n20])))) if i1 > i0 else 0.0
normal = float(np.max(np.abs(np.diff(x[int(1.0 * SR):int(2.0 * SR)]))))
if caiu4:
    print('440 Hz em volta do pior ponto (janelas de 20 ms): comeca a faltar aos %.3f s, volta aos %.3f s; o 1000 Hz no mesmo trecho nao passou de %.1f dB abaixo' % (min(baixo) if baixo else t4, (max(baixo) + 0.02) if baixo else t4, base1 - pior1))
print('TOM A %s: 440 Hz de %.1f a %.1f dB (pior aos %.2f s; faltou por uns %.0f ms); TOM B %s: 1000 Hz de %.1f a %.1f dB; maior salto no trecho %.3f (normal %.3f); arquivo de %.1f s' % (
    'CAIU' if caiu4 else 'inteiro', float(a4.min()), float(a4.max()), t4, dur_ms, 'CAIU tambem' if caiu1 else 'inteiro', float(b1.min()), float(b1.max()), salto, normal, dur))
