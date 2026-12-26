# Mede, na GRAVACAO, a diferenca entre o clarao e o bip de um video tocado pela fonte de midia (3.6, achado da 1.8).
# Uso: python analisar-sincronia.py <gravacao.mkv> <rotulo>
# No arquivo tocado, o bip comeca no MESMO instante do quadro branco. Diferenca positiva = o som chega depois da imagem.
import sys
import numpy as np
import av

def diz(t): print(t, flush=True)
def confere(nome, ok, detalhe=''): diz(('[PASSOU] ' if ok else '[FALHOU] ') + nome + (' ' + detalhe if detalhe else ''))

gravacao, rotulo = sys.argv[1], sys.argv[2]
SR = 48000
claros = []; tempos = []
with av.open(gravacao) as c:
    v = c.streams.video[0]
    fps = float(v.average_rate)
    for q in c.decode(v):
        t = float(q.pts * v.time_base)
        y = q.to_ndarray(format='gray')
        h, w = y.shape
        # o video entra na cena no tamanho dele (640x360 numa tela de 1280x720): ocupa o quarto de cima a esquerda
        tempos.append(t); claros.append(float(y[h // 4 - 8:h // 4 + 8, w // 4 - 8:w // 4 + 8].mean()) > 128)
with av.open(gravacao) as c:
    a = c.streams.audio[0]
    r = av.AudioResampler(format='fltp', layout='mono', rate=SR)
    ped = []; t0 = None
    for q in c.decode(a):
        if t0 is None: t0 = float(q.pts * a.time_base)
        for f in r.resample(q): ped.append(f.to_ndarray()[0])
    x = np.concatenate(ped) if ped else np.zeros(0)
claros = np.array(claros); tempos = np.array(tempos)
ini = np.flatnonzero(claros[1:] & ~claros[:-1]) + 1
t_clarao = tempos[ini]
forte = np.abs(x) > 0.1
bi = np.flatnonzero(forte[1:] & ~forte[:-1]) + 1
# um bip tem 20 ms: fica so o comeco de cada um (pelo menos 300 ms de distancia do anterior)
t_bip = []
for i in bi:
    t = t0 + i / SR
    if not t_bip or t - t_bip[-1] > 0.3: t_bip.append(t)
t_bip = np.array(t_bip)
diz(f'  [{rotulo}] gravacao a {fps:.0f} quadros por segundo: {len(t_clarao)} claroes e {len(t_bip)} bips achados')
if len(t_clarao) < 10 or len(t_bip) < 10:
    confere(f'[{rotulo}] claroes e bips suficientes para medir', False); sys.exit(0)
pares = []
for t in t_clarao:
    k = int(np.argmin(np.abs(t_bip - t)))
    if abs(t_bip[k] - t) < 0.4: pares.append((t, (t_bip[k] - t) * 1000.0))
# cada vez que o video e tocado de novo ha um intervalo maior que 2 s sem clarao
execucoes = [[]]
for i, (t, d) in enumerate(pares):
    if i and t - pares[i - 1][0] > 2.0: execucoes.append([])
    execucoes[-1].append(d)
execucoes = [e for e in execucoes if len(e) >= 5]
medianas = []
for n, e in enumerate(execucoes, 1):
    med = float(np.median(e)); medianas.append(med)
    diz(f'    [{rotulo}] vez {n}: {len(e)} claroes; som menos imagem: mediana {med:+.1f} ms (de {min(e):+.1f} a {max(e):+.1f}); dentro da mesma vez varia {max(e) - min(e):.1f} ms')
confere(f'[{rotulo}] medida feita nas 5 vezes que o video tocou', len(execucoes) >= 5, f'({len(execucoes)})')
if medianas:
    quadro = 1000.0 / fps
    diz(f'  [{rotulo}] RESULTADO: entre uma vez e outra, a diferenca som-imagem vai de {min(medianas):+.1f} a {max(medianas):+.1f} ms (espalha {max(medianas) - min(medianas):.1f} ms; um quadro da gravacao dura {quadro:.1f} ms)')
    fora = [x for x in medianas if abs(x) > 30.0]
    confere(f'[{rotulo}] nenhuma vez com som e imagem a mais de 30 ms um do outro (alvo do lider)', not fora, '(' + ', '.join(f'{x:+.1f}' for x in medianas) + ' ms)')
