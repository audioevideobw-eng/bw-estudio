# Prova 3.14: hora de cada clarao da IMAGEM do programa e hora de cada bip na saida do aparelho de bancada,
# as duas anotadas contra o relogio do computador (nanossegundos), em arquivos separados.
# Uso: python analisar-som-imagem.py <claroes.txt> <bips.txt> [inicio_ns fim_ns]
# Diz: a diferenca som - imagem de cada par, a tendencia em ms por minuto, e, a cada salto da diferenca,
# qual das duas series saiu do passo de 1 segundo (a imagem ou o som).
import sys
import numpy as np

def ler(arq):
    try:
        return np.array([int(l) for l in open(arq).read().split() if l.strip().isdigit()], dtype=np.float64) / 1e6
    except OSError:
        return np.array([])

cl, bp = ler(sys.argv[1]), ler(sys.argv[2])
if len(sys.argv) > 4:
    a, b = float(sys.argv[3]) / 1e6, float(sys.argv[4]) / 1e6
    cl = cl[(cl >= a - 500) & (cl <= b + 500)]; bp = bp[(bp >= a) & (bp <= b)]
if len(cl) < 5 or len(bp) < 5:
    print('RESULTADO pares=0'); sys.exit(0)

# O video tem um clarao e um bip por segundo: casando cada bip com o clarao MAIS PERTO, um erro de +400 e um de -600
# sao o mesmo numero (foi assim que li invertido o defeito de 26/12; quem viu foi o lider). O que desempata e a VIRADA do
# video que repete: ali a pausa e de 2 s, na imagem e no som. Cada virada do som e casada com a virada da imagem mais
# perto (ate 6 s), e essa distancia guia o casamento dos bips em volta. Sem virada (video sem repetir), vale o mais perto.
def viradas(x):
    d = np.diff(x)
    return x[1:][(d > 1500) & (d < 2600)]
vc, vb = viradas(cl), viradas(bp)
guia_t, guia_s = [], []
for t in vb:
    if len(vc):
        k = int(np.argmin(np.abs(vc - t)))
        if abs(t - vc[k]) <= 6000:
            guia_t.append(t); guia_s.append(t - vc[k])
guia_t, guia_s = np.array(guia_t), np.array(guia_s)
pares = []
for t in bp:
    s = float(guia_s[int(np.argmin(np.abs(guia_t - t)))]) if len(guia_t) else 0.0
    k = int(np.argmin(np.abs(cl - (t - s))))
    d = t - cl[k]
    if abs(d - s) <= 500:
        pares.append((t, cl[k], d))
if len(guia_s):
    print('CADA VIRADA (s desde o 1o bip: som menos imagem em ms): ' + ' '.join('%.0f:%+.0f' % ((t - bp[0]) / 1000.0, v) for t, v in zip(guia_t, guia_s)))
    print('VIRADAS casadas: %d; som menos imagem nelas: menor=%.1f maior=%.1f ms' % (len(guia_s), guia_s.min(), guia_s.max()))
p = np.array(pares)
t0 = p[0, 0]
minutos = (p[:, 0] - t0) / 60000.0
dif = p[:, 2]
incl, corte = np.polyfit(minutos, dif, 1) if len(p) > 3 and minutos[-1] > 0.2 else (0.0, float(dif.mean()))
print('RESULTADO pares=%d minutos=%.2f menor=%.1f maior=%.1f media=%.1f mediana=%.1f tendencia_ms_por_minuto=%.3f' % (
    len(p), minutos[-1], dif.min(), dif.max(), dif.mean(), float(np.median(dif)), incl))

# cada serie contra o seu proprio passo: o video tem um clarao e um bip por segundo
def passos(x):
    d = np.diff(x)
    fora = d - np.round(d / 1000.0) * 1000.0      # quanto cada intervalo saiu de um multiplo de 1 s
    return d, fora
dc, fc = passos(p[:, 1]); db, fb = passos(p[:, 0])
print('IMAGEM intervalos entre claroes: fora do passo de 1 s, em ms: menor=%.1f maior=%.1f; acima de 5 ms: %d de %d' % (fc.min(), fc.max(), int((np.abs(fc) > 5).sum()), len(fc)))
print('SOM    intervalos entre bips:    fora do passo de 1 s, em ms: menor=%.1f maior=%.1f; acima de 5 ms: %d de %d' % (fb.min(), fb.max(), int((np.abs(fb) > 5).sum()), len(fb)))

saltos = np.nonzero(np.abs(np.diff(dif)) > 5)[0]
print('SALTOS da diferenca (mais de 5 ms de um par para o seguinte): %d' % len(saltos))
da_imagem = 0; do_som = 0
for i in saltos[:40]:
    quem = 'IMAGEM' if abs(fc[i]) > abs(fb[i]) else 'SOM'
    if quem == 'IMAGEM': da_imagem += 1
    else: do_som += 1
    print('  aos %.1f s: diferenca %+.1f -> %+.1f ms; o clarao veio %+.1f ms fora do passo, o bip %+.1f ms -> quem saltou: %s' % (
        (p[i + 1, 0] - t0) / 1000.0, dif[i], dif[i + 1], fc[i], fb[i], quem))
for i in saltos[40:]:
    if abs(fc[i]) > abs(fb[i]): da_imagem += 1
    else: do_som += 1
print('QUEM saltos_da_imagem=%d saltos_do_som=%d' % (da_imagem, do_som))
# os valores que a diferenca assume: num dente de serra sao poucos patamares que se repetem
pat = np.round(dif / 2.0) * 2.0
vals, cont = np.unique(pat, return_counts=True)
print('PATAMARES (ms: quantos pares): ' + ' '.join('%+.0f:%d' % (v, c) for v, c in zip(vals, cont)))
# pior caso por minuto: se for dente de serra, repete e nao aumenta
por_min = []
for m in range(int(minutos[-1]) + 1):
    s = dif[(minutos >= m) & (minutos < m + 1)]
    if len(s): por_min.append('%d:%+.0f..%+.0f' % (m + 1, s.min(), s.max()))
print('POR MINUTO (menor..maior): ' + ' '.join(por_min))

# tranco provocado (prova da volta): o maior degrau para cima da diferenca, e em quanto tempo ela volta para dentro de 40 ms e fica
if len(dif) > 6:
    d1 = np.diff(dif)
    k = int(np.argmax(d1))
    if d1[k] >= 80:
        depois = dif[k + 1:]; quando = p[k + 1:, 0]
        fora = np.nonzero(np.abs(depois) > 40)[0]
        ultimo_fora = int(fora[-1]) if len(fora) else -1
        voltou = (quando[ultimo_fora + 1] - quando[0]) / 1000.0 if ultimo_fora + 1 < len(depois) else -1.0
        resto = depois[ultimo_fora + 1:]
        print('TRANCO degrau=%.1f antes=%.1f logo_depois=%.1f voltou_em_s=%.1f pares_fora=%d depois_da_volta_menor=%.1f depois_da_volta_maior=%.1f pares_depois=%d' % (
            d1[k], dif[k], depois[0], voltou, len(fora), resto.min() if len(resto) else 0, resto.max() if len(resto) else 0, len(resto)))
    else:
        print('TRANCO nenhum (maior degrau para cima: %.1f ms)' % d1[k])
