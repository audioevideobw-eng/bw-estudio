# Analisa a gravacao da prova das rotas de som (tarefa 3.9b-1).
# Uso: python analisar-rotas.py <gravacao.mkv> <eventos.json> <rotulo>
# Escreve linhas "[PASSOU] ..." / "[FALHOU] ..." / "  ..." na saida.
import json, sys
import numpy as np
import av

SR = 48000
TONS = {'Tom A': 440.0, 'Tom B': 1000.0, 'Tom C': 2500.0}
AMP = 0.25
TEM = -20.0     # dB: o tom esta la
NAO_TEM = -60.0  # dB: o tom nao esta la (limite da ordem do lider)

def diz(t): print(t, flush=True)
def confere(nome, ok, detalhe=''): diz(('[PASSOU] ' if ok else '[FALHOU] ') + nome + (' ' + detalhe if detalhe else ''))

def ler(caminho):
    with av.open(caminho) as c: n = len(c.streams.audio)
    trilhas = []
    for i in range(n):
        pedacos = []
        with av.open(caminho) as c:
            r = av.AudioResampler(format='fltp', layout='stereo', rate=SR)
            for quadro in c.decode(audio=i):
                for f in r.resample(quadro): pedacos.append(f.to_ndarray().mean(axis=0))
            for f in r.resample(None): pedacos.append(f.to_ndarray().mean(axis=0))
        trilhas.append(np.concatenate(pedacos).astype(np.float64) if pedacos else np.zeros(0))
    return trilhas

def nivel(x, f, a, b):
    """nivel do tom f entre as amostras a e b, em dB (0 dB = onda cheia)"""
    seg = x[a:b]
    if len(seg) < 480: return -200.0
    t = np.arange(a, b) / SR
    amp = 2.0 * abs(np.mean(seg * np.hanning(len(seg)) * np.exp(-2j * np.pi * f * t))) / 0.5
    return 20.0 * np.log10(max(amp, 1e-10))

def fase(x, f, a, b):
    t = np.arange(a, b) / SR
    return np.angle(np.mean(x[a:b] * np.exp(-2j * np.pi * f * t)))

caminho, arq_eventos, rotulo = sys.argv[1], sys.argv[2], sys.argv[3]
ev = json.load(open(arq_eventos, encoding='utf-8-sig'))
eventos = ev['eventos']; inicial = ev['inicial']; fim_cmd = ev['fim']
trilhas = ler(caminho) if not caminho.endswith('.npy') else list(np.load(caminho))
dur = min(len(t) for t in trilhas) / SR if trilhas else 0
diz(f'  [{rotulo}] gravacao: {len(trilhas)} trilhas de som, {dur:.1f} s; comandos ate {fim_cmd:.1f} s')
confere(f'[{rotulo}] a gravacao tem as 6 trilhas separadas', len(trilhas) == 6, f'({len(trilhas)})')
if len(trilhas) != 6: sys.exit(0)

# estado esperado de cada (tom, mistura) ao longo do tempo
MARGEM = 0.7
def janelas(tom, mistura):
    """lista de (inicio, fim, ligado) longe das viradas"""
    estado = bool(inicial[tom][str(mistura)])
    pontos = [(0.0, estado)]
    for e in eventos:
        if e['fonte'] == tom and e['mistura'] == mistura:
            pontos.append((e['t'], bool(e['ligar'])))
    pontos.append((min(fim_cmd, dur), None))
    saida = []
    for (t0, est), (t1, _) in zip(pontos, pontos[1:]):
        a, b = t0 + MARGEM, t1 - MARGEM
        if b - a >= 0.4: saida.append((a, b, est))
    return saida

diz(f'  [{rotulo}] nivel de cada tom em cada trilha, longe das viradas (dB; o tom cheio da -12):')
tudo_ok = True
for m in range(1, 7):
    linha = []
    for tom, f in TONS.items():
        lig = [nivel(trilhas[m-1], f, int(a*SR), int(b*SR)) for a, b, est in janelas(tom, m) if est]
        des = [nivel(trilhas[m-1], f, int(a*SR), int(b*SR)) for a, b, est in janelas(tom, m) if not est]
        pior_lig = min(lig) if lig else None; pior_des = max(des) if des else None
        ok = (pior_lig is None or pior_lig >= TEM) and (pior_des is None or pior_des <= NAO_TEM)
        tudo_ok = tudo_ok and ok
        linha.append(f"{tom}: ligado {'%.1f' % pior_lig if pior_lig is not None else '-'} ({len(lig)}), desligado {'%.1f' % pior_des if pior_des is not None else '-'} ({len(des)}){'' if ok else ' <<<'}")
    diz(f'    trilha {m}: ' + ' | '.join(linha))
confere(f'[{rotulo}] em cada trilha so os tons ligados: ligado acima de {TEM:.0f} dB, desligado abaixo de {NAO_TEM:.0f} dB', tudo_ok)

# mudar uma rota nao mexe nas outras: tons que nunca foram desligados numa trilha ficam com o nivel parado
pior = 0.0; quem = ''
for m in (1, 2):
    for tom, f in TONS.items():
        mexeu = any(e['fonte'] == tom and e['mistura'] == m for e in eventos)
        if mexeu: continue
        n = [nivel(trilhas[m-1], f, a, a + 9600) for a in range(int(2.0*SR), int((min(fim_cmd, dur) - 1.0)*SR) - 9600, 4800)]
        var = max(n) - min(n)
        if var >= pior and min(n) >= TEM: pior, quem = var, f'{tom} na trilha {m}'
confere(f'[{rotulo}] mudar uma rota nao mexe nas outras: tons que ficaram ligados nao variam', bool(quem) and pior <= 0.05, f'(maior variacao: {pior:.4f} dB, {quem})')

# viradas do Tom B na trilha 5 (so ele entra la): salto entre amostras e tempo da subida/descida
x = trilhas[4]; f = TONS['Tom B']
periodo = int(round(SR / f))
env = np.lib.stride_tricks.sliding_window_view(np.abs(x), periodo).max(axis=1) if len(x) > periodo else np.zeros(0)
acima = env > (AMP * 0.5)
viradas = np.flatnonzero(acima[1:] != acima[:-1])
viradas = [int(v) for v in viradas if 2400 < v < len(x) - 2400]
salto_parado = AMP * 2 * np.pi * f / SR
saltos, tempos = [], []
for v in viradas:
    a, b = v - 1440, v + 1440
    saltos.append(float(np.max(np.abs(np.diff(x[a:b]))) / salto_parado))
    e = env[a:b]
    cheio = np.flatnonzero(e >= AMP * 0.98); vazio = np.flatnonzero(e <= AMP * 0.02)
    if len(cheio) and len(vazio):
        if acima[v + 1]:  # subida
            ult_vazio = vazio[vazio < (v - a) + 1]; pri_cheio = cheio[cheio > (v - a)]
            if len(ult_vazio) and len(pri_cheio): tempos.append((pri_cheio[0] - ult_vazio[-1]) * 1000.0 / SR)
        else:             # descida
            ult_cheio = cheio[cheio < (v - a) + 1]; pri_vazio = vazio[vazio > (v - a)]
            if len(ult_cheio) and len(pri_vazio): tempos.append((pri_vazio[0] - ult_cheio[-1]) * 1000.0 / SR)
esperadas = sum(1 for e in eventos if e['fonte'] == 'Tom B' and e['mistura'] == 5)
diz(f'  [{rotulo}] viradas do Tom B na trilha 5: achadas {len(viradas)} (comandos: {esperadas})')
if saltos:
    diz(f'  [{rotulo}] maior salto entre amostras em cada virada, em vezes o salto normal da onda: ' + ' '.join('%.2f' % s for s in saltos))
    diz(f'  [{rotulo}] SALTO: pior {max(saltos):.2f}x, mediana {float(np.median(saltos)):.2f}x (1,00 = igual a onda parada)')
if tempos:
    diz(f'  [{rotulo}] TEMPO da subida/descida (de 2% a 98%), ms: min {min(tempos):.1f}, max {max(tempos):.1f}; cada: ' + ' '.join('%.1f' % t for t in tempos))
json.dump({'saltos': saltos, 'tempos': tempos, 'viradas': len(viradas), 'esperadas': esperadas}, open(arq_eventos.replace('.json', '-medidas.json'), 'w'))

# sincronia: o Tom C (nunca mexido nas trilhas 1 e 2) e o Tom A entre as trilhas 1 e 2, antes e depois
def atraso(tom, ma, mb, a, b):
    f = TONS[tom]; d = fase(trilhas[ma-1], f, a, b) - fase(trilhas[mb-1], f, a, b)
    d = (d + np.pi) % (2 * np.pi) - np.pi
    return d / (2 * np.pi * f) * SR
ini = (int(1.5*SR), int(3.0*SR)); fimj = (int((min(fim_cmd, dur) - 2.2)*SR), int((min(fim_cmd, dur) - 0.8)*SR))
antes = atraso('Tom A', 1, 2, *ini); depois = atraso('Tom A', 1, 2, *fimj)
diz(f'  [{rotulo}] sincronia do Tom A entre a trilha 1 (desligada e religada) e a trilha 2 (sempre ligada): antes {antes:.3f} amostra, depois {depois:.3f} amostra')
tem_som = all(nivel(trilhas[m-1], TONS['Tom A'], *j) >= TEM for m in (1, 2) for j in (ini, fimj))
confere(f'[{rotulo}] sincronia igual antes e depois de desligar e religar', tem_som and abs(antes) < 0.2 and abs(depois) < 0.2, f'(diferenca {abs(depois - antes):.3f} amostra)')

# correcao 4: rota desligada com a fonte calada nao vaza a descida quando o som volta
c = ev.get('calada')
if c:
    f = TONS['Tom C']; x6 = trilhas[5]; x1 = trilhas[0]
    antes6 = nivel(x6, f, int((c['liga'] + 0.8) * SR), int((c['pausa'] - 0.4) * SR))
    calado1 = nivel(x1, f, int((c['pausa'] + 0.6) * SR), int((c['volta'] - 0.3) * SR))
    fim_c = min(c['fim'], dur) - 0.3
    voltou1 = nivel(x1, f, int((c['volta'] + 1.5) * SR), int(fim_c * SR))
    pedaco = x6[int((c['desliga'] + 0.4) * SR):int(fim_c * SR)]
    pico = float(np.max(np.abs(pedaco))) if len(pedaco) else 1.0
    pico_db = 20.0 * np.log10(max(pico, 1e-10))
    diz(f'  [{rotulo}] fonte calada: Tom C na trilha 6 antes de parar {antes6:.1f} dB; na trilha 1 com a fonte parada {calado1:.1f} dB e depois de voltar {voltou1:.1f} dB')
    confere(f'[{rotulo}] a prova da fonte calada mediu de verdade (tom presente antes, fonte calou, fonte voltou)', antes6 >= TEM and calado1 <= NAO_TEM and voltou1 >= TEM)
    confere(f'[{rotulo}] rota desligada com a fonte calada: nada vaza na trilha 6 quando o som volta (pico abaixo de -60 dB)', len(pedaco) > SR and pico_db <= NAO_TEM, f'(pico {pico_db:.1f} dB em {len(pedaco) / SR:.1f} s)')
