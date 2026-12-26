# Analisa o arquivo do aparelho de bancada (float de 32 bits, 2 canais, 48 kHz) para a prova 3.14b.
# Uso: python analisar-tomadas.py continuo <arquivo.f32>     -> o tom nao pode piscar entre o primeiro e o ultimo som
#      python analisar-tomadas.py rajadas  <arquivo.f32>     -> conta os trechos de som separados por silencio
import sys
import numpy as np

modo, arq = sys.argv[1], sys.argv[2]
x = np.fromfile(arq, dtype=np.float32)
x = x[: len(x) // 2 * 2].reshape(-1, 2)[:, 0]
SR = 48000
jan = 240  # 5 ms
n = len(x) // jan
if n < 10:
    print('RESULTADO vazio'); sys.exit(0)
rms = np.sqrt((x[: n * jan].reshape(n, jan) ** 2).mean(axis=1))
som = rms > 0.01

if modo == 'continuo':
    onde = np.nonzero(som)[0]
    if len(onde) < 200:
        print('RESULTADO sem_som'); sys.exit(0)
    a, b = onde[0] + 40, onde[-1] - 40          # 200 ms de folga em cada ponta
    trecho = rms[a:b]
    med = float(np.median(trecho))
    menor = float(trecho.min()); maior = float(trecho.max())
    quedas = int((trecho < 0.9 * med).sum())
    print('RESULTADO segundos=%.1f mediana=%.4f menor=%.4f maior=%.4f janelas_abaixo_de_90_por_cento=%d pior_em_s=%.2f' % (
        (b - a) * jan / SR, med, menor, maior, quedas, (a + int(trecho.argmin())) * jan / SR))
    # estalo: o maior salto de uma amostra para a seguinte, contra o maior salto da propria onda (tom de 440 Hz)
    y = x[a * jan:b * jan]
    passo = np.abs(np.diff(y)); pico = float(np.percentile(np.abs(y), 99.9))
    proprio = pico * 2 * np.pi * 440.0 / SR
    print('SALTO maior=%.5f da_onda=%.5f vezes=%.3f aos_s=%.3f' % (float(passo.max()), proprio, float(passo.max()) / proprio if proprio > 0 else 0, (a * jan + int(passo.argmax())) / SR))
else:
    # rajadas: som separado por pelo menos 150 ms de silencio; cada rajada com sua duracao
    lim = 30
    rajadas = []; ini = None; quieto = 0
    for i, s in enumerate(som):
        if s:
            if ini is None: ini = i
            quieto = 0
        elif ini is not None:
            quieto += 1
            if quieto >= lim:
                rajadas.append((ini, i - quieto + 1)); ini = None
    if ini is not None: rajadas.append((ini, len(som)))
    dur = [round((b - a) * jan / SR, 2) for a, b in rajadas]
    print('RESULTADO rajadas=%d menor_duracao=%.2f maior_duracao=%.2f' % (len(dur), min(dur) if dur else 0, max(dur) if dur else 0))
    print('DURACOES ' + ' '.join(str(d) for d in dur))
