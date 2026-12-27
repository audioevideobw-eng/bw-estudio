# Prova do item 4: o que SAIU DE VERDADE (gravacao) quando a midia da mesa foi mexida pelo controle remoto.
#   python analisar-midia-remota.py <gravacao> nome=seg,...
# Video de prova: 8 faixas de 20 s, cada uma de uma cor (R G B W Y C M K); tom de 440 Hz o tempo todo.
# Limites, os mesmos da prova D2 (escritos antes de rodar): estalo = maior salto entre amostras ate 1,5 vez o do tom tocando;
# calado = abaixo de -60 dB por mais de 1,5 s.
import sys
import numpy as np
import av

SR = 48000
grav = sys.argv[1]
T = {}
for par in (sys.argv[2] if len(sys.argv) > 2 else '').split(','):
    if '=' in par:
        k, v = par.split('='); T[k] = float(v)

def classe(m):
    r, g, b = [int(v) for v in m]
    alto = lambda v: v > 180
    baixo = lambda v: v < 80
    if alto(r) and baixo(g) and baixo(b): return 'R'
    if baixo(r) and alto(g) and baixo(b): return 'G'
    if baixo(r) and baixo(g) and alto(b): return 'B'
    if alto(r) and alto(g) and alto(b): return 'W'
    if alto(r) and alto(g) and baixo(b): return 'Y'
    if baixo(r) and alto(g) and alto(b): return 'C'
    if alto(r) and baixo(g) and alto(b): return 'M'
    if all(105 < v < 150 for v in (r, g, b)) and max(r, g, b) - min(r, g, b) < 12: return 'K'
    return '-'

tv = []; cl = []
c = av.open(grav)
for f in c.decode(video=0):
    if f.pts is None: continue
    q = f.to_ndarray(format='rgb24')[::8, ::8].astype(np.int32); h, w, _ = q.shape
    # o video de prova tem 640 x 360 e fica no canto de cima, a esquerda
    tv.append(float(f.pts * f.time_base)); cl.append(classe(q[h // 16:h // 6, w // 16:w // 6].reshape(-1, 3).mean(axis=0)))
c.close()
tv = np.array(tv)
c = av.open(grav); partes = []
rs = av.AudioResampler(format='flt', layout='mono', rate=SR)
for f in c.decode(audio=0):
    for g in rs.resample(f): partes.append(g.to_ndarray().reshape(-1))
c.close()
x = np.concatenate(partes) if partes else np.zeros(1, dtype=np.float32)

def trecho(t0, t1):
    i0 = int(np.searchsorted(tv, t0)); i1 = int(np.searchsorted(tv, t1)); return cl[i0:max(i1, i0 + 1)]
def primeira(letras, t0, t1):
    i0 = int(np.searchsorted(tv, t0)); i1 = int(np.searchsorted(tv, t1))
    for i in range(i0, min(i1, len(cl))):
        if cl[i] in letras: return float(tv[i]), cl[i]
    return None, None
def db(t0, t1):
    s = x[int(max(0, t0) * SR):int(max(0, t1) * SR)]
    if len(s) < 100: return -120.0
    return float(20 * np.log10(max(1e-6, np.sqrt(np.mean(s.astype(np.float64) ** 2)))))
def salto(t0, t1):
    s = x[int(max(0, t0) * SR):int(max(0, t1) * SR)]
    return float(np.max(np.abs(np.diff(s)))) if len(s) > 2 else 0.0
def diz(ok, nome, detalhe=''):
    print('[%s] %s %s' % ('PASSOU' if ok else 'FALHOU', nome, detalhe))
def f2(v): return '?' if v is None else '%.2f' % v

fim = T.get('fim', float(tv[-1]) if len(tv) else 0.0)
corte = T.get('corte', 0.0)
# todos os silencios de mais de 1,5 s entre o corte e o fim, achados na propria gravacao
silencios = []; t = corte + 1.0; g0 = None
while t < fim:
    calado = db(t, t + 0.1) < -60.0
    if calado and g0 is None: g0 = t
    if not calado and g0 is not None:
        if t - g0 >= 1.5: silencios.append((g0, t))
        g0 = None
    t += 0.05
diz(len(silencios) == 1, 'NA GRAVACAO: pausado no ar pelo controle remoto, o som fica calado UMA vez so (pausar duas vezes nao soltou o som no meio)',
    '(%d silencio(s): %s)' % (len(silencios), '; '.join('%s a %s s' % (f2(a), f2(b)) for a, b in silencios)))
for g0, g1 in silencios[:1]:
    if 'arPausa' in T and 'arVolta' in T:
        diz(abs(g0 - T['arPausa']) <= 1.5 and abs(g1 - T['arVolta']) <= 1.5, 'NA GRAVACAO: o silencio comeca no pedido de pausar e acaba no pedido de tocar (ate 1,5 s de cada um)',
            '(pedidos em %s e %s s; silencio de %s a %s s)' % (f2(T['arPausa']), f2(T['arVolta']), f2(g0), f2(g1)))
    parado = set(trecho(g0 + 0.3, g1 - 0.3))
    diz(len(parado) == 1 and '-' not in parado, 'NA GRAVACAO: pausado no ar, o quadro do video fica parado na tela (a mesma cor o tempo todo)', '(%s)' % ''.join(sorted(parado)))
    normal = salto(g0 - 1.2, g0 - 0.4)
    naPausa = salto(g0 - 0.4, g0 + 0.3); naVolta = salto(g1 - 0.3, g1 + 0.6)
    diz(normal > 0 and naPausa <= normal * 1.5, 'NA GRAVACAO: pausar no ar pelo controle remoto nao da estalo (maior salto entre amostras ate 1,5 vez o do tom tocando)', '(%.2f vez)' % (naPausa / normal if normal > 0 else 0))
    diz(normal > 0 and naVolta <= normal * 1.5, 'NA GRAVACAO: voltar a tocar pelo controle remoto nao da estalo', '(%.2f vez)' % (naVolta / normal if normal > 0 else 0))
if 'corte' in T:
    tq, cor = primeira('RGBWYCMK', T['corte'] - 0.5, T['corte'] + 3.0)
    diz(cor == 'Y', 'NA GRAVACAO: o video entrou no ar na faixa do ponto marcado pelo controle remoto (88 s = amarelo), nao no comeco', '(%s em %s s)' % (cor, f2(tq)))
if 'arVai' in T:
    tq, cor = primeira('M', T['arVai'] - 0.2, T['arVai'] + 3.0)
    diz(tq is not None, 'NA GRAVACAO: ir a 130 s no ar mostra a faixa de 120 a 140 s (magenta) em ate 3 s', '(em %s s; pedido em %s s)' % (f2(tq), f2(T['arVai'])))
if 'arInicio' in T:
    tq, cor = primeira('R', T['arInicio'] - 0.2, T['arInicio'] + 3.0)
    diz(tq is not None, 'NA GRAVACAO: voltar ao comeco no ar mostra a primeira faixa (vermelho) em ate 3 s', '(em %s s; pedido em %s s)' % (f2(tq), f2(T['arInicio'])))
    sem = [c for c in trecho(T['arInicio'] + 0.0, T['arInicio'] + 3.0) if c == '-']
    print('  so medido: quadros sem cor de faixa nos 3 s depois de voltar ao comeco: %d' % len(sem))
print('FIM DA LEITURA')
