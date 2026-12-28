# Gravacao longa com dois tons parados (440 Hz e 1000 Hz): conta os ESCORREGOES de tempo pela fase de cada tom.
#   python analisar-tom-longo.py <gravacao | som.npy>
# Um escorregao = a fase de um tom da um degrau que FICA (compara 40 a 200 ms antes com 40 a 200 ms depois; limite 0,2 rad = 11 graus).
# Degraus dos dois tons a menos de 0,3 s um do outro contam como UM escorregao ("juntos").
# NAO ve: escorregao de multiplo exato de 25 ms (1200 amostras), em que os dois tons voltam a mesma fase.
# A linha que comeca com RESUMO e a que vale.
import sys
import numpy as np
SR = 48000
if sys.argv[1].endswith('.npy'):   # so para conferir o analisador com som feito na conta
    x = np.load(sys.argv[1]).astype(np.float32)
else:
    import av
    partes = []
    with av.open(sys.argv[1]) as c:
        a = c.streams.audio[0]
        r = av.AudioResampler(format='flt', layout='mono', rate=SR)
        for q in c.decode(a):
            for o in r.resample(q):
                partes.append(o.to_ndarray().reshape(-1))
    x = np.concatenate(partes) if partes else np.zeros(SR, dtype=np.float32)
dur = len(x) / SR
B = 240            # blocos de 5 ms
nb = len(x) // B
def tom(f):
    c = np.empty(nb, dtype=np.complex128)
    passo = 4000   # em pedacos, para nao gastar memoria
    for i in range(0, nb, passo):
        j = min(i + passo, nb)
        n = np.arange(i * B, j * B)
        c[i:j] = (x[i * B:j * B] * np.exp(-2j * np.pi * f * n / SR)).reshape(-1, B).sum(axis=1)
    k = np.cumsum(np.concatenate([[0], c]))
    j40 = k[8:] - k[:-8]                       # janelas de 40 ms a cada 5 ms
    t = (np.arange(len(j40)) * B + 4 * B) / SR  # meio da janela
    return t, j40
def degraus(f):
    t, c = tom(f)
    ok = (t > 1.0) & (t < dur - 0.5)
    t, c = t[ok], c[ok]
    if len(c) < 400: return [], [], 0.0
    amp = np.abs(c); base = float(np.median(amp))
    ph = np.unwrap(np.angle(c))
    k, g = 40, 8
    # mediana corrida barata: media de 32 pontos antes e depois (a fase e lisa fora do degrau)
    s = np.cumsum(np.concatenate([[0], ph]))
    antes = (s[k - g:len(ph) - k - g] - s[0:len(ph) - 2 * k]) / (k - g)                 # i-k .. i-g
    depois = (s[2 * k:len(ph)] - s[k + g:len(ph) - k + g]) / (k - g)                   # i+g .. i+k
    d = depois - antes                                                                # para i = k .. len-k
    d = d - np.median(d)                      # tom um fio fora da nota vira um valor parado, que sai aqui
    d = (d + np.pi) % (2 * np.pi) - np.pi
    achados = []
    i = 0
    while i < len(d):
        if abs(d[i]) > 0.2:
            j = min(i + 2 * k, len(d))
            m = i + int(np.argmax(np.abs(d[i:j])))
            achados.append((float(t[m + k]), float(d[m])))
            i = m + 2 * k
        else:
            i += 1
    # buracos: nivel 6 dB ou mais abaixo do normal
    baixo = amp < base * 0.5
    bur = []
    i = 0
    while i < len(baixo):
        if baixo[i]:
            j = i
            while j < len(baixo) and baixo[j]: j += 1
            bur.append((float(t[i]), (j - i) * 5.0))
            i = j
        else:
            i += 1
    return achados, bur, 20.0 * np.log10(max(base / (8 * B) * 2.0, 1e-9))
dA, bA, nA = degraus(440.0)
dB, bB, nB = degraus(1000.0)
PA, PB = SR / 440.0, SR / 1000.0
def casa(a, b):
    # menor escorregao (em amostras) que explica os dois degraus
    melhor = None
    for ka in range(-30, 31):
        da = a + ka * PA
        kb = round((da - b) / PB)
        erro = abs(da - (b + kb * PB))
        if erro <= 3.0 and (melhor is None or abs(da) < abs(melhor)): melhor = da
    return melhor
ev = []
usadoB = set()
for ta, pa in dA:
    sa = pa / (2 * np.pi) * PA
    par = [(abs(tb - ta), i) for i, (tb, pb) in enumerate(dB) if abs(tb - ta) < 0.3 and i not in usadoB]
    if par:
        i = min(par)[1]; usadoB.add(i); sb = dB[i][1] / (2 * np.pi) * PB
        j = casa(sa, sb)
        ev.append((ta, 'os dois', 'A %+.0f, B %+.0f amostras%s' % (sa, sb, (' = %+.0f amostras (%+.2f ms)' % (j, j / 48.0)) if j is not None else ' (as duas contas nao fecham num numero so)')))
    else:
        ev.append((ta, 'so o Tom A', 'A %+.0f amostras, a menos de voltas de %.0f' % (sa, PA)))
for i, (tb, pb) in enumerate(dB):
    if i not in usadoB:
        ev.append((tb, 'so o Tom B', 'B %+.0f amostras, a menos de voltas de %.0f' % (pb / (2 * np.pi) * PB, PB)))
ev.sort()
for t, quem, conta in ev[:80]:
    print('  aos %8.2f s: %s: %s' % (t, quem, conta))
if len(ev) > 80: print('  (mais %d, nao listados)' % (len(ev) - 80))
for nome, bur in (('Tom A', bA), ('Tom B', bB)):
    for t, ms in bur[:20]:
        print('  buraco no %s aos %.2f s por %.0f ms' % (nome, t, ms))
n2 = sum(1 for e in ev if e[1] == 'os dois'); na = sum(1 for e in ev if e[1] == 'so o Tom A'); nb_ = sum(1 for e in ev if e[1] == 'so o Tom B')
print('RESUMO: %.0f s de som; escorregoes %d (os dois tons juntos %d, so o Tom A %d, so o Tom B %d); buracos A %d, B %d; nivel A %.1f dB, B %.1f dB' % (dur, len(ev), n2, na, nb_, len(bA), len(bB), nA, nB))
