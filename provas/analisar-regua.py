# Regua propria da 3.9b-2 (lider, 27/12 08h43): o MESMO som em duas fontes, na mesma saida, medido uma contra a outra
# no arquivo da saida. A fonte "Par E" so tem som no lado esquerdo e a "Par D" so no direito; o som e o mesmo.
# Uso: python analisar-regua.py <sala.f32> <numero da abertura>
import sys
import numpy as np
def diz(t): print(t, flush=True)
def confere(nome, ok, detalhe=''): diz(('[PASSOU] ' if ok else '[FALHOU] ') + nome + (' ' + detalhe if detalhe else ''))
x = np.fromfile(sys.argv[1], dtype='<f4'); x = x[:len(x) // 2 * 2].reshape(-1, 2).astype(np.float64); vez = sys.argv[2]
TAXA = 48000
def atraso(trecho):
    """quantas amostras o lado direito (Par D) vem DEPOIS do esquerdo (Par E); procura ate 200 ms para cada lado"""
    e, d = trecho[:, 0], trecho[:, 1]
    n = 1 << int(np.ceil(np.log2(len(e) * 2)))
    c = np.fft.irfft(np.fft.rfft(d, n) * np.conj(np.fft.rfft(e, n)), n)
    faixa = 9600
    cand = np.concatenate([c[:faixa + 1], c[-faixa:]]); k = int(np.argmax(cand))
    desl = k if k <= faixa else k - (2 * faixa + 1)
    forca = float(cand[k] / (np.sqrt((e ** 2).sum() * (d ** 2).sum()) + 1e-12))
    return desl, forca
som = np.where((np.abs(x[:, 0]) > 0.01) & (np.abs(np.roll(x[:, 1], 0)) >= 0))[0]
temE = np.where(np.abs(x[:, 0]) > 0.01)[0]; temD = np.where(np.abs(x[:, 1]) > 0.01)[0]
if len(temE) < TAXA * 25 or len(temD) < TAXA * 25:
    confere(f'abertura {vez}: as duas fontes tocaram na Sala por mais de 25 s', False, f'(esquerdo {len(temE) / TAXA:.1f} s, direito {len(temD) / TAXA:.1f} s com som)')
    sys.exit(0)
ini = max(temE[0], temD[0]) + 3 * TAXA; fim = min(temE[-1], temD[-1]) - TAXA
a1, f1 = atraso(x[ini:ini + 8 * TAXA]); a2, f2 = atraso(x[fim - 8 * TAXA:fim])
dura = (fim - ini) / TAXA
diz(f'  abertura {vez}: Par D contra Par E: comeco {a1:+d} amostras = {a1 * 1000 / TAXA:+.3f} ms; fim ({dura:.0f} s depois) {a2:+d} amostras = {a2 * 1000 / TAXA:+.3f} ms (semelhanca {f1:.2f} e {f2:.2f})')
confere(f'abertura {vez}: a medida e firme (os dois lados sao o mesmo som: semelhanca acima de 0,9)', f1 > 0.9 and f2 > 0.9, f'({f1:.2f} e {f2:.2f})')
confere(f'abertura {vez}: o mesmo som por duas fontes na Sala fica a ate 15 ms um do outro', abs(a1) * 1000 / TAXA <= 15.0 and abs(a2) * 1000 / TAXA <= 15.0, f'(comeco {a1 * 1000 / TAXA:+.3f} ms, fim {a2 * 1000 / TAXA:+.3f} ms)')
confere(f'abertura {vez}: a diferenca fica parada dentro da rodada (ate 1 ms entre o comeco e o fim)', abs(a1 - a2) * 1000 / TAXA <= 1.0, f'({abs(a1 - a2)} amostras = {abs(a1 - a2) * 1000 / TAXA:.3f} ms)')
diz(f'NUMERO abertura {vez}: {a1 * 1000 / TAXA:+.3f} ms')
