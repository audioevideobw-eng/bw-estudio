# Prova do D7 (volume e Mudo do MASTER): compara, no mesmo arquivo, a trilha da Gravacao (nunca tocada pelo Master)
# com a trilha da Transmissao (que segue o Master). As duas recebem o mesmo tom.
#   python analisar-d7.py <gravacao> nome=seg,...
import sys
import numpy as np
import av

grav = sys.argv[1]
T = {p.split('=')[0]: float(p.split('=')[1]) for p in sys.argv[2].split(',') if '=' in p}
SR = 48000

def trilha(n):
    c = av.open(grav)
    if len(c.streams.audio) <= n: return None
    rs = av.AudioResampler(format='s32p', layout='stereo', rate=SR)
    p = []
    for f in c.decode(audio=n):
        for g in rs.resample(f): p.append(g.to_ndarray())
    c.close()
    return np.concatenate(p, axis=1) if p else None

def diz(ok, nome, detalhe=''):
    print('[%s] %s %s' % ('PASSOU' if ok else 'FALHOU', nome, detalhe))

c = av.open(grav); print('trilhas de som no arquivo: %d (%s)' % (len(c.streams.audio), ', '.join(s.codec_context.name for s in c.streams.audio))); c.close()
a = trilha(0); b = trilha(1)
if a is None or b is None:
    diz(False, 'NO ARQUIVO: as duas trilhas (Gravacao e Transmissao) existem'); print('FIM DA LEITURA'); sys.exit(0)
n = min(a.shape[1], b.shape[1]); a = a[:, :n].astype(np.int64); b = b[:, :n].astype(np.int64)
def jan(t0, t1): return slice(int(max(0, t0) * SR), int(max(0, t1) * SR))
def db(x): return float(20 * np.log10(max(1.0, float(np.sqrt(np.mean(x.astype(np.float64) ** 2)))) / 2147483648.0))
def salto(x): return float(np.max(np.abs(np.diff(x.astype(np.float64))))) if x.shape[-1] > 2 else 0.0

# 1) em 0 dB, antes de qualquer toque: igual amostra por amostra
s = jan(T['zeroA'] + 0.5, T['menos6'] - 0.5)
dif = int(np.count_nonzero(a[:, s] != b[:, s])); tot = a[:, s].size
diz(dif == 0 and tot > SR, 'NO ARQUIVO: com o MASTER em 0 dB a Transmissao sai IGUAL a Gravacao, amostra por amostra', '(%d amostras diferentes em %d; nivel %.2f dB)' % (dif, tot, db(a[:, s])))
# 2) em -6 dB: a Transmissao 6 dB abaixo, a Gravacao igual
s = jan(T['menos6'] + 1.0, T['zeroB'] - 0.5)
queda = db(b[:, s]) - db(a[:, s])
diz(abs(queda + 6.0) <= 0.1, 'NO ARQUIVO: MASTER em -6 dB: a Transmissao fica 6 dB abaixo (ate 0,1) e a Gravacao nao muda', '(Transmissao %.2f dB; Gravacao %.2f dB; diferenca %.2f)' % (db(b[:, s]), db(a[:, s]), queda))
# 3) de volta a 0 dB: igual de novo
s = jan(T['zeroB'] + 1.0, T['mudo'] - 0.5)
dif = int(np.count_nonzero(a[:, s] != b[:, s])); tot = a[:, s].size
diz(dif == 0 and tot > SR, 'NO ARQUIVO: de volta a 0 dB, a Transmissao volta a sair IGUAL, amostra por amostra', '(%d amostras diferentes em %d)' % (dif, tot))
# 4) Mudo: Transmissao calada, Gravacao intacta, sem estalo na descida nem na subida
s = jan(T['mudo'] + 1.0, T['semMudo'] - 0.5)
diz(db(b[:, s]) < -90 and db(a[:, s]) > -20, 'NO ARQUIVO: Mudo do MASTER: a Transmissao cala (abaixo de -90 dB) e a Gravacao continua', '(Transmissao %.1f dB; Gravacao %.1f dB)' % (db(b[:, s]), db(a[:, s])))
normal = salto(b[0, jan(T['zeroB'] + 1.0, T['mudo'] - 0.5)])
desc = salto(b[0, jan(T['mudo'] - 0.5, T['mudo'] + 3.0)]); sub = salto(b[0, jan(T['semMudo'] - 0.5, T['semMudo'] + 3.0)])
movs = salto(b[0, jan(T['menos6'] - 0.5, T['menos6'] + 3.0)])
diz(normal > 0 and desc <= normal * 1.5 and sub <= normal * 1.5, 'NO ARQUIVO: ligar e desligar o Mudo nao da estalo (maior salto ate 1,5 vez o do tom)', '(descida %.2f vez; subida %.2f vez)' % (desc / normal if normal else 0, sub / normal if normal else 0))
diz(normal > 0 and movs <= normal * 1.5, 'NO ARQUIVO: mexer no volume nao da estalo', '(%.2f vez)' % (movs / normal if normal else 0))
# 5) a rampa do Mudo: do cheio ao calado em perto de 10 ms
x = np.abs(b[0, jan(T['mudo'] - 0.5, T['mudo'] + 3.0)].astype(np.float64)); cheio = np.percentile(np.abs(b[0, jan(T['zeroB'] + 1.0, T['mudo'] - 0.5)].astype(np.float64)), 99.9)
env = np.array([x[i:i + 48].max() for i in range(0, len(x) - 48, 48)])   # de 1 em 1 ms
acima = np.where(env > 0.9 * cheio)[0]; abaixo = np.where(env < 0.01 * cheio)[0]
if len(acima) and len(abaixo) and abaixo[abaixo > acima[-1]].size:
    ms = int(abaixo[abaixo > acima[-1]][0] - acima[-1])
    diz(3 <= ms <= 25, 'NO ARQUIVO: o Mudo desce em rampa perto de 10 ms (nem corte seco, nem demora)', '(%d ms de 90%% a 1%%)' % ms)
else:
    diz(False, 'NO ARQUIVO: o Mudo desce em rampa perto de 10 ms', '(nao achei a descida)')
# 6) depois do Mudo: igual de novo
s = jan(T['semMudo'] + 1.0, T['fim'] - 0.5)
dif = int(np.count_nonzero(a[:, s] != b[:, s])); tot = a[:, s].size
diz(dif == 0 and tot > SR // 2, 'NO ARQUIVO: sem Mudo e em 0 dB, a Transmissao sai IGUAL de novo', '(%d amostras diferentes em %d)' % (dif, tot))
print('FIM DA LEITURA')
