# Item B (Mistura da gravacao): o que ficou no ARQUIVO gravado.
# Gravacao com dois tons: 440 Hz (Tom A, fica o tempo todo) e 1000 Hz (Tom B, desmarcado e marcado de novo gravando).
#   python analisar-mistura.py <gravacao> <segundo em que saiu> <segundo em que voltou>
# Limites escritos antes de rodar: fora = 1000 Hz pelo menos 40 dB abaixo de quando esta dentro; o 440 Hz nao cai mais de 1 dB
# em nenhum trecho; a saida e a volta acontecem ate 1,5 s do toque; o arquivo e um so e nao tem buraco (duracao do som = duracao
# entre o primeiro e o ultimo quadro, com 0,2 s de folga).
import sys
import numpy as np
import av

def diz(ok, nome, detalhe=''): print(('[PASSOU] ' if ok else '[FALHOU] ') + nome + (' ' + detalhe if detalhe else ''), flush=True)

grav, saiu, voltou = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
SR = 48000
partes = []; primeiro = None; ultimo = None
with av.open(grav) as c:
    a = c.streams.audio[0]
    r = av.AudioResampler(format='flt', layout='mono', rate=SR)
    for q in c.decode(a):
        if q.pts is not None:
            t = float(q.pts * a.time_base)
            primeiro = t if primeiro is None else primeiro
            ultimo = t + q.samples / float(q.sample_rate)
        for o in r.resample(q):
            partes.append(o.to_ndarray().reshape(-1))
x = np.concatenate(partes) if partes else np.zeros(1, dtype=np.float32)
dur = len(x) / SR
print('  arquivo: %.2f s de som; do primeiro ao ultimo quadro: %.2f s' % (dur, (ultimo or 0) - (primeiro or 0)))
diz(abs(dur - ((ultimo or 0) - (primeiro or 0))) <= 0.2, 'NO ARQUIVO: um arquivo so, sem buraco no som (a gravacao nao parou)', '(%.2f s de som em %.2f s)' % (dur, (ultimo or 0) - (primeiro or 0)))

def nivel(f, t0, t1):
    s = x[int(max(t0, 0) * SR):int(min(t1, dur) * SR)]
    if len(s) < SR // 10: return -120.0
    t = np.arange(len(s)) / SR
    j = np.hanning(len(s))
    v = 2.0 * abs(np.sum(s * j * np.exp(-2j * np.pi * f * t))) / np.sum(j)
    return 20.0 * np.log10(max(v, 1e-9))

passo = 0.25
tempos = np.arange(1.0, dur - 0.5, passo)
b = np.array([nivel(1000.0, t, t + passo) for t in tempos])
a4 = np.array([nivel(440.0, t, t + passo) for t in tempos])
# As marcas sao batidas ANTES de cada clique (o clique sai 0,2 s depois). A queda e a volta sao achadas NO ARQUIVO; o trecho
# "fora" e o que fica entre as duas, com 0,5 s de folga de cada lado (a primeira versao media ate depois do clique de voltar).
dentro = float(np.median(b[tempos < saiu - 1.0])) if np.any(tempos < saiu - 1.0) else -120.0
caiu = tempos[(b < dentro - 20.0) & (tempos > saiu - 1.0)]
tCaiu = float(caiu[0]) if len(caiu) else None
subiu = tempos[(b > dentro - 3.0) & (tempos > (tCaiu if tCaiu is not None else saiu) + 1.0)]
tSubiu = float(subiu[0]) if len(subiu) else None
fora = (tempos > (tCaiu if tCaiu is not None else saiu) + 0.5) & (tempos < (tSubiu if tSubiu is not None else dur) - 0.5)
volta = tempos > (tSubiu if tSubiu is not None else voltou) + 1.0
print('  1000 Hz: dentro %.1f dB; caiu em %s s; voltou em %s s; pior no trecho fora %.1f dB' % (dentro, '%.2f' % tCaiu if tCaiu is not None else '-', '%.2f' % tSubiu if tSubiu is not None else '-', float(b[fora].max()) if fora.any() else 0))
diz(tCaiu is not None and fora.any() and float(b[fora].max()) <= dentro - 40.0, 'NO ARQUIVO: desmarcado, o Tom B (1000 Hz) fica pelo menos 40 dB abaixo', '(%.1f dB abaixo, em %.1f s medidos)' % (dentro - (float(b[fora].max()) if fora.any() else dentro), float(fora.sum()) * passo))
diz(volta.any() and abs(float(np.median(b[volta])) - dentro) <= 1.0, 'NO ARQUIVO: marcado de novo, o Tom B volta no mesmo nivel (ate 1 dB)', '(%.1f contra %.1f dB)' % (float(np.median(b[volta])) if volta.any() else 0, dentro))
diz(tCaiu is not None and -0.3 <= tCaiu - saiu <= 1.5, 'NO ARQUIVO: a saida acontece ate 1,5 s do toque', '(toque em %.2f s; caiu em %s s)' % (saiu, '%.2f' % tCaiu if tCaiu is not None else '-'))
diz(tSubiu is not None and -0.3 <= tSubiu - voltou <= 1.5, 'NO ARQUIVO: a volta acontece ate 1,5 s do toque', '(toque em %.2f s; voltou em %s s)' % (voltou, '%.2f' % tSubiu if tSubiu is not None else '-'))
diz(float(a4.max() - a4.min()) <= 1.0, 'NO ARQUIVO: o Tom A (440 Hz), que ficou marcado, nao muda de nivel em nenhum trecho (ate 1 dB)', '(de %.1f a %.1f dB)' % (float(a4.min()), float(a4.max())))
# onde o Tom A mais caiu, e quanto saltou ali (so medido: ajuda a dizer se foi um corte no som da fonte ou outra coisa)
iPior = int(np.argmin(a4)); tPior = float(tempos[iPior])
print('  so medido: o 440 Hz mais baixo foi %.1f dB aos %.2f s; maior salto entre amostras ali %.4f (com os tons tocando: %.4f); 1000 Hz nesse quarto de segundo: %.1f dB' % (
    float(a4[iPior]), tPior, float(np.max(np.abs(np.diff(x[int(tPior * SR):int((tPior + passo) * SR)])))) if dur > tPior + passo else 0.0,
    float(np.max(np.abs(np.diff(x[int(max(saiu - 3.0, 0) * SR):int(max(saiu - 1.0, 0.1) * SR)])))), float(b[iPior])))
caiu = [tCaiu] if tCaiu is not None else []
subiu = [tSubiu] if tSubiu is not None else []
# estalo: maior salto entre amostras na virada, contra o maior salto com os dois tons tocando (limite da casa: 1,5 vez)
def salto(t0, t1):
    s = x[int(max(t0, 0) * SR):int(min(t1, dur) * SR)]
    return float(np.max(np.abs(np.diff(s)))) if len(s) > 1 else 0.0
normal = salto(saiu - 3.0, saiu - 1.0)
if len(caiu) and len(subiu):
    diz(normal > 0 and salto(float(caiu[0]) - 0.5, float(caiu[0]) + 0.5) <= normal * 1.5, 'NO ARQUIVO: tirar a fonte gravando nao da estalo (maior salto ate 1,5 vez o normal)', '(%.2f vez)' % (salto(float(caiu[0]) - 0.5, float(caiu[0]) + 0.5) / normal if normal else 0))
    diz(normal > 0 and salto(float(subiu[0]) - 0.5, float(subiu[0]) + 0.5) <= normal * 1.5, 'NO ARQUIVO: por a fonte de volta gravando nao da estalo', '(%.2f vez)' % (salto(float(subiu[0]) - 0.5, float(subiu[0]) + 0.5) / normal if normal else 0))
print('FIM DA LEITURA')
