# Confere a saida de bancada gravada com um relogio de aparelho diferente do relogio do programa (3.9b-2, correcao do lider).
# Uso: python analisar-relogio.py <saida.f32> <hz do aparelho de bancada> <rotulo>
# A fonte e um tom de 1000 Hz. O arquivo esta no ritmo do aparelho: tocado a <hz>, o tom volta a ter 1000 Hz.
import sys
import numpy as np

def diz(t): print(t, flush=True)
def confere(nome, ok, detalhe=''): diz(('[PASSOU] ' if ok else '[FALHOU] ') + nome + (' ' + detalhe if detalhe else ''))

caminho, hz, rotulo = sys.argv[1], float(sys.argv[2]), sys.argv[3]
bruto = np.fromfile(caminho, dtype='<f4')
x = bruto[:len(bruto) // 2 * 2].reshape(-1, 2)[:, 0].astype(np.float64)
SR = 48000
com_som = np.flatnonzero(np.abs(x) > 0.05)
if len(com_som) < 60 * SR:
    confere(f'[{rotulo}] a saida tem mais de 60 s de tom', False, f'({len(com_som) / SR:.1f} s)'); sys.exit(0)
# do primeiro som (mais 1 s, para a rampa de entrada) ate 1 s antes do fim
a, b = int(com_som[0]) + SR, len(x) - SR
y = x[a:b]
confere(f'[{rotulo}] a saida tem mais de 60 s de tom', True, f'({len(y) / SR:.1f} s medidos)')

# buraco: silencio no meio do tom. Um tom de 1 kHz a 0,25 nunca fica 8 amostras seguidas abaixo de 0,005
quieto = np.abs(y) < 0.005
corridas = 0; i = 0
janela = np.convolve(quieto.astype(np.int32), np.ones(8, dtype=np.int32), 'valid')
corridas = int(np.count_nonzero(janela == 8))
confere(f'[{rotulo}] nenhum buraco de silencio no meio do tom', corridas == 0, f'({corridas} trechos)')

# salto entre amostras, em vezes o salto normal da propria onda (mediana do maior salto por janela de 100 ms)
d = np.abs(np.diff(y))
n = len(d) // 4800
por_janela = d[:n * 4800].reshape(n, 4800).max(axis=1)
normal = float(np.median(por_janela))
pior = float(por_janela.max()) / normal
confere(f'[{rotulo}] nenhum salto maior que 1,10x o da propria onda, do comeco ao fim', pior <= 1.10, f'(pior {pior:.3f}x em {n} janelas de 100 ms)')

# nivel constante: o tom nao some nem dobra (emenda mal feita mudaria o nivel)
picos = np.abs(y[:n * 4800]).reshape(n, 4800).max(axis=1)
confere(f'[{rotulo}] nivel do tom parado do comeco ao fim', picos.min() > 0.245 and picos.max() < 0.255, f'(pico de {picos.min():.4f} a {picos.max():.4f}; o tom tem 0,2500)')

# frequencia no arquivo, por contagem de passagens por zero no ultimo minuto: seguiu o relogio do aparelho?
z = y[-60 * SR:]
cruz = np.flatnonzero((z[:-1] < 0) & (z[1:] >= 0))
# posicao fina de cada passagem (interpolada) e ajuste de reta
fino = cruz + (-z[cruz]) / (z[cruz + 1] - z[cruz])
periodo = (fino[-1] - fino[0]) / (len(fino) - 1)
f_arquivo = SR / periodo          # como se o arquivo fosse tocado a 48.000
esperado = 1000.0 * SR / hz       # o programa manda 1000 Hz; o aparelho anda a <hz>
diz(f'  [{rotulo}] no ultimo minuto o tom esta a {f_arquivo:.4f} Hz no arquivo; seguindo o relogio do aparelho seria {esperado:.4f}; sem seguir, 1000.0000')
if abs(hz - SR) > 1:
    confere(f'[{rotulo}] no ultimo minuto a saida anda no relogio do aparelho (diferenca menor que 0,003%)', abs(f_arquivo - esperado) / esperado < 3e-5, f'(erro {abs(f_arquivo - esperado) / esperado * 100:.5f}%)')
