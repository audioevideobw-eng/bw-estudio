# Le a GRAVACAO do programa e escreve a hora (em ns, pelo relogio do arquivo) de cada clarao e de cada bip,
# no mesmo formato dos arquivos do aparelho de bancada, para o analisar-som-imagem.py.
# Uso: python gravacao-claroes-e-bips.py <gravacao> <claroes.txt> <bips.txt>
import sys
import av
import numpy as np

c = av.open(sys.argv[1])
cl = []; antes = False
for f in c.decode(video=0):
    if f.pts is None: continue
    claro = float(f.to_ndarray(format='gray')[::8, ::8].mean()) > 120
    if claro and not antes: cl.append(int(float(f.pts * f.time_base) * 1e9))
    antes = claro
c.close()
c = av.open(sys.argv[1])
r = av.AudioResampler(format='flt', layout='mono', rate=48000)
bp = []; quieto = 10 ** 9; pos = None
for f in c.decode(audio=0):
    if f.pts is None: continue
    if pos is None: pos = int(round(float(f.pts * f.time_base) * 48000))
    for g in r.resample(f):
        x = np.abs(g.to_ndarray().reshape(-1))
        alto = x > 0.05
        for i in range(len(x)):
            if alto[i]:
                if quieto > 14400: bp.append(int((pos + i) / 48000.0 * 1e9))
                quieto = 0
            else:
                quieto += 1
        pos += len(x)
c.close()
open(sys.argv[2], 'w').write(''.join('%d\n' % t for t in cl))
open(sys.argv[3], 'w').write(''.join('%d\n' % t for t in bp))
print('gravacao: %d claroes, %d bips' % (len(cl), len(bp)))
