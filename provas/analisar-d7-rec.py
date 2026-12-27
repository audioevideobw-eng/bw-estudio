# Prova do D7 (o que o REC grava): em cada trecho do arquivo, o nivel de cada tom.
#   Master = 1000 Hz, Switcher = 400 Hz, Interface = 2500 Hz
#   python analisar-d7-rec.py <gravacao> master=seg,switcher=seg,interface=seg,propria=seg,fim=seg
import sys
import numpy as np
import av

grav = sys.argv[1]
T = [(p.split('=')[0], float(p.split('=')[1])) for p in sys.argv[2].split(',') if '=' in p]
T.sort(key=lambda x: x[1])
SR = 48000
c = av.open(grav); rs = av.AudioResampler(format='fltp', layout='stereo', rate=SR); p = []
for f in c.decode(audio=0):
    for g in rs.resample(f): p.append(g.to_ndarray())
c.close()
x = np.concatenate(p, axis=1)[0].astype(np.float64)
TONS = {'1000 Hz (Master)': 1000.0, '400 Hz (Switcher)': 400.0, '2500 Hz (Interface)': 2500.0}
ESPERADO = {'master': ['1000 Hz (Master)'], 'switcher': ['400 Hz (Switcher)'], 'interface': ['2500 Hz (Interface)'],
            'propria': ['1000 Hz (Master)', '400 Hz (Switcher)']}

def nivel(seg, hz):
    if len(seg) < SR // 2: return -120.0
    n = (len(seg) // SR) * SR; seg = seg[:n]
    t = np.arange(n) / SR; j = np.hanning(n)
    a = 2 * abs(np.sum(seg * j * np.exp(-2j * np.pi * hz * t))) / j.sum()
    return float(20 * np.log10(max(a, 1e-7)))
def diz(ok, nome, detalhe=''): print('[%s] %s %s' % ('PASSOU' if ok else 'FALHOU', nome, detalhe))

print('gravacao: %.1f s de som' % (len(x) / SR))
for i, (nome, t0) in enumerate(T[:-1]):
    t1 = T[i + 1][1]
    seg = x[int((t0 + 2.0) * SR):int((t1 - 0.7) * SR)]
    niveis = {k: nivel(seg, hz) for k, hz in TONS.items()}
    chave = nome.rstrip('0123456789')
    quer = ESPERADO.get(chave, [])
    ok = all(niveis[k] > -20 for k in quer) and all(niveis[k] < -60 for k in TONS if k not in quer)
    diz(ok, 'NO ARQUIVO: gravando "%s", so entra o que a escolha manda (os outros tons abaixo de -60 dB)' % nome,
        '(' + '; '.join('%s %.1f dB' % (k, v) for k, v in niveis.items()) + ')')
# troca no meio sem buraco: perto de cada troca, nenhuma janela de 50 ms cai abaixo de -40 dB
for i, (nome, t0) in enumerate(T[1:-1]):
    seg = x[int((t0 - 1.0) * SR):int((t0 + 3.0) * SR)]
    jan = SR // 20; menor = 0.0
    for k in range(0, len(seg) - jan, jan // 2):
        r = np.sqrt(np.mean(seg[k:k + jan] ** 2)); d = 20 * np.log10(max(r, 1e-7)); menor = min(menor, d)
    salto = float(np.max(np.abs(np.diff(seg)))) if len(seg) > 2 else 0.0
    diz(menor > -40 and salto < 0.25, 'NO ARQUIVO: a troca para "%s" nao deixa buraco nem estalo' % nome, '(menor nivel em 50 ms: %.1f dB; maior salto entre amostras: %.3f)' % (menor, salto))
print('FIM DA LEITURA')
