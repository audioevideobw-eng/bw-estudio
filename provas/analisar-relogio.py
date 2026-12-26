# Confere a saida de bancada gravada com um relogio de aparelho diferente do relogio do programa (3.9b-2, correcao do lider).
# Uso: python analisar-relogio.py <saida.f32> <hz do aparelho de bancada> <rotulo>
# A fonte e um tom de 1000 Hz. O arquivo esta no ritmo do aparelho: tocado a <hz>, o tom volta a ter 1000 Hz.
import sys
import numpy as np

def diz(t): print(t, flush=True)
def confere(nome, ok, detalhe=''): diz(('[PASSOU] ' if ok else '[FALHOU] ') + nome + (' ' + detalhe if detalhe else ''))

caminho, hz, rotulo = sys.argv[1], float(sys.argv[2]), sys.argv[3]
gravacao = sys.argv[4] if len(sys.argv) > 4 else None
bruto = np.fromfile(caminho, dtype='<f4')
x = bruto[:len(bruto) // 2 * 2].reshape(-1, 2)[:, 0].astype(np.float64)
SR = 48000

def silencios(v, minimo=8):
    """trechos seguidos de pelo menos 'minimo' amostras abaixo de 0,005: lista de (comeco, tamanho). Um tom de 1 kHz a 0,25
    nunca fica 8 amostras seguidas assim. Conta SILENCIOS, nao posicoes de janela."""
    q = np.abs(v) < 0.005
    borda = np.diff(np.concatenate(([0], q.astype(np.int8), [0])))
    ini = np.flatnonzero(borda == 1); fim = np.flatnonzero(borda == -1)
    return [(int(a), int(b - a)) for a, b in zip(ini, fim) if b - a >= minimo]

com_som = np.flatnonzero(np.abs(x) > 0.05)
if len(com_som) < 60 * SR:
    confere(f'[{rotulo}] a saida tem mais de 60 s de tom', False, f'({len(com_som) / SR:.1f} s)'); sys.exit(0)
# A prova desliga o tom por 1 s logo depois de comecar a gravar: esse silencio comprido e a MARCA que acerta o tempo
# da saida com o da trilha gravada. A medida comeca meio segundo depois da marca e vai ate 1 s antes do fim.
t0 = int(com_som[0])
todos = silencios(x[t0:len(x) - SR])
marca = next(((a, n) for a, n in todos if n >= 0.5 * hz), None)
if marca:
    zero = t0 + marca[0] + marca[1]
    a = zero + SR // 2
else:
    zero = None
    a = t0 + SR
b = len(x) - SR
y = x[a:b]
confere(f'[{rotulo}] a saida tem mais de 60 s de tom', True, f'({len(y) / SR:.1f} s medidos' + ('' if marca else '; SEM a marca de 1 s') + ')')
na_saida = silencios(y)

# a mesma mistura (trilha 5, a do Fone) gravada pelo programa: o que ja estava vazio ANTES da nossa saida
na_trilha = None
if gravacao and zero is not None:
    import av
    with av.open(gravacao) as c:
        fl = c.streams.audio[4]
        r = av.AudioResampler(format='fltp', layout='mono', rate=SR)
        ped = []
        for q in c.decode(fl):
            for f in r.resample(q): ped.append(f.to_ndarray()[0])
    g = np.concatenate(ped).astype(np.float64)
    som_g = np.flatnonzero(np.abs(g) > 0.05)
    if len(som_g):
        sg = silencios(g[int(som_g[0]):int(som_g[-1])])
        mg = next(((p, n) for p, n in sg if n >= 0.5 * SR), None)
        if mg:
            zero_g = int(som_g[0]) + mg[0] + mg[1]
            na_trilha = [((int(som_g[0]) + p - zero_g) / SR, n) for p, n in sg if (int(som_g[0]) + p) > zero_g + SR // 2]
            diz(f'  [{rotulo}] trilha 5 gravada pelo programa (a mesma mistura do Fone): {len(na_trilha)} silencio(s) depois da marca'
                + ''.join(f'; aos {t:.3f} s, {n} amostras ({n / 48.0:.1f} ms)' for t, n in na_trilha[:12]))
    if na_trilha is None: diz(f'  [{rotulo}] nao achei a marca de 1 s na trilha 5 gravada: sem comparacao')

nossos = []; de_antes = []
for p, n in na_saida:
    t = (a + p - zero) / hz if zero is not None else (p / hz)
    veio = na_trilha is not None and any(abs(t - tt) < 0.30 for tt, nn in na_trilha)
    (de_antes if veio else nossos).append((t, n))
    diz(f'  [{rotulo}] silencio na SAIDA aos {t:.3f} s depois da marca: {n} amostras ({n * 1000.0 / hz:.1f} ms) -> ' + ('tambem esta na trilha 5: veio de ANTES da saida' if veio else ('NAO esta na trilha 5: e da saida' if na_trilha is not None else 'sem trilha para comparar')))
diz(f'  [{rotulo}] silencios na saida: {len(na_saida)} ({len(de_antes)} vieram de antes, {len(nossos)} sao da saida)')
if na_trilha is not None:
    so_na_trilha = [(t, n) for t, n in na_trilha if not any(abs(t - tt) < 0.30 for tt, nn in de_antes)]
    if so_na_trilha: diz(f'  [{rotulo}] silencios que estao na trilha 5 e NAO apareceram na saida: {len(so_na_trilha)}')
confere(f'[{rotulo}] nenhum buraco de silencio que seja da saida', len(nossos) == 0, f'({len(nossos)} da saida; {len(de_antes)} vieram de antes)' if na_trilha is not None else f'({len(nossos)}; sem trilha para comparar, todo silencio conta como da saida)')

# salto entre amostras, em vezes o salto normal da propria onda (mediana do maior salto por janela de 100 ms).
# As janelas onde ha um silencio que veio de antes ficam fora: a borda do vazio que entrou e um salto que nao e nosso.
d = np.abs(np.diff(y))
n = len(d) // 4800
por_janela = d[:n * 4800].reshape(n, 4800).max(axis=1)
normal = float(np.median(por_janela))
fora = set()
for t, tam in de_antes:
    p = int(t * hz) + zero - a
    for k in range((p - 4800) // 4800, (p + tam + 4800) // 4800 + 1): fora.add(k)
vale = np.array([k not in fora for k in range(n)])
pior = float(por_janela[vale].max()) / normal if vale.any() else 0.0
confere(f'[{rotulo}] nenhum salto maior que 1,10x o da propria onda, do comeco ao fim', pior <= 1.10, f'(pior {pior:.3f}x em {int(vale.sum())} janelas de 100 ms; {n - int(vale.sum())} janelas com silencio vindo de antes ficaram fora)')

# nivel constante: o tom nao some nem dobra (emenda mal feita mudaria o nivel)
picos = np.abs(y[:n * 4800]).reshape(n, 4800).max(axis=1)
confere(f'[{rotulo}] nivel do tom parado do comeco ao fim', picos.min() > 0.245 and picos.max() < 0.255, f'(pico de {picos.min():.4f} a {picos.max():.4f}; o tom tem 0,2500)')

# frequencia no arquivo, por contagem de passagens por zero no ultimo minuto: seguiu o relogio do aparelho?
# o trecho medido nao pode ter silencio dentro (um vazio no meio estraga a contagem): o maior trecho limpo dos ultimos 90 s
cortes = [0] + [q for p, tam in na_saida for q in (p, p + tam)] + [len(y)]
limpos = [(cortes[k], cortes[k + 1]) for k in range(0, len(cortes), 2) if cortes[k + 1] > len(y) - 90 * SR]
ca, cb = max(limpos, key=lambda par: par[1] - max(par[0], len(y) - 90 * SR))
ca = max(ca + 480, len(y) - 90 * SR, cb - 60 * SR); cb -= 480
z = y[ca:cb]
diz(f'  [{rotulo}] relogio medido num trecho limpo de {len(z) / SR:.1f} s perto do fim')
cruz = np.flatnonzero((z[:-1] < 0) & (z[1:] >= 0))
# posicao fina de cada passagem (interpolada) e ajuste de reta
fino = cruz + (-z[cruz]) / (z[cruz + 1] - z[cruz])
periodo = (fino[-1] - fino[0]) / (len(fino) - 1)
f_arquivo = SR / periodo          # como se o arquivo fosse tocado a 48.000
esperado = 1000.0 * SR / hz       # o programa manda 1000 Hz; o aparelho anda a <hz>
diz(f'  [{rotulo}] no trecho medido o tom esta a {f_arquivo:.4f} Hz no arquivo; seguindo o relogio do aparelho seria {esperado:.4f}; sem seguir, 1000.0000')
if abs(hz - SR) > 1:
    confere(f'[{rotulo}] no fim a saida anda no relogio do aparelho (diferenca menor que 0,003%)', abs(f_arquivo - esperado) / esperado < 3e-5, f'(erro {abs(f_arquivo - esperado) / esperado * 100:.5f}%)')
