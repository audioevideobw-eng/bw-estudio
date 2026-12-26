# Compara o som que foi para a GRAVACAO com o que foi para a TRANSMISSAO (tarefa 3.9b-1, correcao 1 do lider).
# Uso: python analisar-transmissao.py <gravacao> <transmissao.npy | trilha6> <rotulo>
# Tom A (440 Hz) so na Gravacao; Tom B (1000 Hz) so na Transmissao; Tom C (2500 Hz) nas duas.
import sys
import numpy as np
import av

SR = 48000
TONS = {'Tom A': 440.0, 'Tom B': 1000.0, 'Tom C': 2500.0}
TEM, NAO_TEM = -20.0, -60.0

def diz(t): print(t, flush=True)
def confere(nome, ok, detalhe=''): diz(('[PASSOU] ' if ok else '[FALHOU] ') + nome + (' ' + detalhe if detalhe else ''))

def trilhas_de(caminho):
    with av.open(caminho) as c: n = len(c.streams.audio)
    saida = []
    for i in range(n):
        p = []
        with av.open(caminho) as c:
            r = av.AudioResampler(format='fltp', layout='stereo', rate=SR)
            for q in c.decode(audio=i):
                for f in r.resample(q): p.append(f.to_ndarray().mean(axis=0))
        saida.append(np.concatenate(p).astype(np.float64) if p else np.zeros(0))
    return saida

def nivel(x, f):
    """pior e melhor nivel do tom em janelas de 1 s, sem o primeiro 1,5 s e o ultimo 1 s"""
    a, b = int(1.5 * SR), len(x) - SR
    n = []
    for i in range(a, b - SR, SR // 2):
        seg = x[i:i + SR]; t = np.arange(i, i + SR) / SR
        amp = 2.0 * abs(np.mean(seg * np.hanning(SR) * np.exp(-2j * np.pi * f * t))) / 0.5
        n.append(20.0 * np.log10(max(amp, 1e-10)))
    return (min(n), max(n), len(n)) if n else (None, None, 0)

gravacao, fluxo, rotulo = sys.argv[1], sys.argv[2], sys.argv[3]
tg = trilhas_de(gravacao)
if fluxo == 'trilha6':
    # receptor SRT e o proprio programa: a transmissao volta por uma fonte que so entra na 6a trilha da gravacao.
    # Vale o trecho final, com a transmissao ja chegando.
    x_t = tg[5][-9 * SR:] if len(tg) >= 6 else np.zeros(0)
    tg[0] = tg[0][-9 * SR:]
else:
    x_t = np.load(fluxo).astype(np.float64)
diz(f'  [{rotulo}] gravacao: {len(tg)} trilha(s), {len(tg[0]) / SR if tg else 0:.1f} s; transmissao recebida: {len(x_t) / SR:.1f} s')
confere(f'[{rotulo}] a gravacao tem som e a transmissao chegou ao receptor local', bool(tg) and len(tg[0]) > 6 * SR and len(x_t) > 6 * SR)
if not tg or len(tg[0]) <= 6 * SR or len(x_t) <= 6 * SR: sys.exit(0)
x_g = tg[0]
esperado = {'Tom A': (True, False), 'Tom B': (False, True), 'Tom C': (True, True)}
for tom, f in TONS.items():
    for nome, x, deve in (('gravacao', x_g, esperado[tom][0]), ('transmissao', x_t, esperado[tom][1])):
        pior, melhor, n = nivel(x, f)
        if deve:
            confere(f'[{rotulo}] {tom} ({f:.0f} Hz) ESTA na {nome}', n >= 4 and pior >= TEM, f'(de {pior:.1f} a {melhor:.1f} dB em {n} janelas)')
        else:
            confere(f'[{rotulo}] {tom} ({f:.0f} Hz) NAO esta na {nome} (abaixo de {NAO_TEM:.0f} dB)', n >= 4 and melhor <= NAO_TEM, f'(o mais alto: {melhor:.1f} dB em {n} janelas)')
