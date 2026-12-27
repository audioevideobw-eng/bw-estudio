# Le da GRAVACAO o que foi para o ar na prova do PIP e da vinheta (3.7), quadro a quadro.
# Uso: python analisar-pip.py <gravacao.mkv> <marcas.json> <cenas-de-exemplo.json>
# A tela da prova tem 1280x720 e a gravacao 640x360: cada ponto da gravacao vale 2 da tela.
import json, sys
import numpy as np
import av

def diz(t): print(t, flush=True)
def confere(nome, ok, detalhe=''): diz(('[PASSOU] ' if ok else '[FALHOU] ') + nome + (' ' + detalhe if detalhe else ''))

gravacao, arq, cenas = sys.argv[1], sys.argv[2], sys.argv[3]
m = json.load(open(arq, encoding='utf-8-sig'))
ev = json.load(open(cenas, encoding='utf-8-sig'))
cor_da_fonte = {}
cores = {s['name']: s['settings']['color'] for s in ev['sources'] if s['id'] == 'color_source'}
for s in ev['sources']:
    if s['id'] == 'scene':
        n = cores[s['settings']['items'][0]['name']]
        cor_da_fonte[s['name']] = (n & 255, (n >> 8) & 255, (n >> 16) & 255)
VERDE = (0, 255, 0)
# So entram na conta as cores que a prova usa (bem longe uma da outra): vale a mais proxima, a no maximo 45 de distancia
# em cada canal. A folga cobre a conversao de cor da gravacao; trocar uma cor pela outra exigiria mais de 60.
USADAS = {'Palco aberto': cor_da_fonte['Palco aberto'], 'Slides': cor_da_fonte['Slides'], 'Plateia': cor_da_fonte['Plateia'], 'verde da vinheta': VERDE, 'vermelho': (255, 0, 0), 'azul': (0, 0, 255)}
cor_da_fonte['verde da vinheta'] = VERDE
def dist(rgb, alvo): return max(abs(float(a) - float(b)) for a, b in zip(rgb, alvo))
def nome_da_cor(rgb):
    nome = min(USADAS, key=lambda k: dist(rgb, USADAS[k]))
    return nome if dist(rgb, USADAS[nome]) <= 45 else 'outra (%d,%d,%d)' % tuple(int(v) for v in rgb)
def perto(rgb, alvo): return nome_da_cor(rgb) == next(k for k, v in USADAS.items() if v == tuple(alvo))

quadros = []
with av.open(gravacao) as c:
    v = c.streams.video[0]
    fps = float(v.average_rate)
    for q in c.decode(v):
        quadros.append((float(q.pts * v.time_base), q.to_ndarray(format='rgb24')))
som = None
with av.open(gravacao) as c:
    if c.streams.audio:
        a = c.streams.audio[0]
        r = av.AudioResampler(format='fltp', layout='mono', rate=48000)
        ped = []; t0 = None
        for q in c.decode(a):
            if t0 is None: t0 = float(q.pts * a.time_base)
            for f in r.resample(q): ped.append(f.to_ndarray()[0])
        if ped: som = (t0, np.concatenate(ped))
def nivel(de, ate):
    if som is None: return None
    t0, x = som
    p = x[max(0, int((de - t0) * 48000)):max(0, int((ate - t0) * 48000))]
    if len(p) < 4800: return None
    return 20 * np.log10(max(float(np.sqrt(np.mean(p.astype(np.float64) ** 2))), 1e-9))
def faixa(hz, de, ate):
    """nivel (dB) de um tom de 'hz' em janelas de 50 ms entre de e ate: devolve a lista"""
    if som is None: return []
    t0, x = som
    i0, i1 = max(0, int((de - t0) * 48000)), max(0, int((ate - t0) * 48000))
    j = np.hanning(2400); k = int(round(hz / 20.0)); r = []
    # a gravacao pode acabar antes do fim da janela pedida (o som termina um pouco antes da hora marcada): mede so o que existe
    i1 = min(i1, len(x))
    for i in range(i0, i1 - 2400, 2400):
        X = np.fft.rfft(x[i:i + 2400].astype(np.float64) * j)
        r.append(20 * np.log10(max(2 * abs(X[k]) / j.sum(), 1e-9)))
    return r
def ponto(img, x, y): return img[int(y) - 2:int(y) + 3, int(x) - 2:int(x) + 3].reshape(-1, 3).mean(axis=0)
diz(f'  gravacao a {fps:.0f} quadros por segundo, {len(quadros)} quadros; um quadro dura {1000 / fps:.1f} ms')

def caixa(canto, tamanho):
    # igual ao programa: margem de 3% da largura; caixa de tamanho% da tela; em pontos da gravacao (metade)
    W, H = 1280.0, 720.0; mg = W * 0.03; w = W * tamanho / 100; h = H * tamanho / 100
    x = mg if 'esquerda' in canto else W - mg - w
    y = mg if 'cima' in canto else H - mg - h
    return x / 2, y / 2, w / 2, h / 2

def confere_pip(rotulo, de, ate, fundo, pip, canto=None, tamanho=None):
    """todos os quadros entre de e ate: com pip, a caixa tem a cor da fonte pequena ate a 3 pontos da borda e o resto e o fundo"""
    vistos = 0; ruins = []
    for t, img in quadros:
        if t < de or t > ate: continue
        vistos += 1
        prova = [((320, 180), fundo)]
        if pip:
            x, y, w, h = caixa(canto, tamanho)
            prova = [((x + w / 2, y + h / 2), pip), ((x + 4, y + 4), pip), ((x + w - 4, y + h - 4), pip),
                     ((x - 5, y + h / 2), fundo), ((x + w + 5, y + h / 2), fundo), ((x + w / 2, y - 5), fundo), ((x + w / 2, y + h + 5), fundo)]
        else:
            for cto in ('embaixo direita', 'cima esquerda'):
                x, y, w, h = caixa(cto, 25); prova.append(((x + w / 2, y + h / 2), fundo))
        for (px, py), alvo in prova:
            if 3 <= px < 637 and 3 <= py < 357 and not perto(ponto(img, px, py), cor_da_fonte[alvo]):
                ruins.append((round(t, 2), (round(px), round(py)), nome_da_cor(ponto(img, px, py)), alvo)); break
    confere(rotulo, vistos >= 30 and not ruins, f'({vistos} quadros olhados, {len(ruins)} fora do esperado' + (f'; primeiro: {ruins[0]}' if ruins else '') + ')')

# Cada toque tem duas marcas: 'a' antes de procurar o botao e 'm' depois do clique (que espera meio segundo).
# O efeito acontece entre as duas. Cada janela olhada vai de 0,3 s depois de um 'm' ate a marca 'a' do toque seguinte.
if m['modo'] == 'pip':
    F, P = 'Palco aberto', 'Slides'
    confere_pip('antes de ligar, nao ha PIP no ar', m['a1'] - 2.5, m['a1'] - 0.05, F, None)
    confere_pip('PIP no ar: Slides pequena embaixo a direita, 25% da tela, no lugar certo ate 8 pontos da tela', m['m1'] + 0.3, m['a2'] - 0.05, F, P, 'embaixo direita', 25)
    confere_pip('trocar de canto com o PIP no ar: em cima a esquerda, e o canto antigo volta a ser o fundo', m['m2'] + 0.3, m['a3'] - 0.05, F, P, 'cima esquerda', 25)
    confere_pip('trocar de tamanho com o PIP no ar: Grande, 40% da tela', m['m3'] + 0.3, m['a4'] - 0.05, F, P, 'cima esquerda', 40)
    confere_pip('tirar do ar: nenhum quadro com PIP depois', m['m4'] + 0.3, m['a5'] - 0.05, F, None)
    # quanto demorou para aparecer e para sumir
    x, y, w, h = caixa('embaixo direita', 25)
    apareceu = next((t for t, img in quadros if t > m['a1'] and perto(ponto(img, x + w / 2, y + h / 2), cor_da_fonte[P])), None)
    if apareceu is not None: diz(f"  primeiro quadro com PIP: {(apareceu - m['a1']) * 1000:.0f} ms depois de comecar a procurar o botao e {(m['m1'] - apareceu) * 1000:.0f} ms antes do fim da espera do clique")
    sem = nivel(m['m1'] + 0.3, m['a4'] - 0.05); com = nivel(m['m5'] + 1.0, m['m6'] - 0.2)
    confere('com o PIP no ar o som da fonte pequena NAO entra na gravacao', sem is not None and sem < -60.0, f'({sem:.1f} dB com o PIP no ar)' if sem is not None else '(sem som para medir)')
    confere('o tom existia de verdade: cortando para Slides ele aparece na gravacao', com is not None and com > -30.0, f'({com:.1f} dB com Slides no ar)' if com is not None else '(sem som para medir)')
elif m['modo'] == 'reaberto':
    F, P = 'Palco aberto', 'Slides'
    confere_pip('ao abrir o evento de novo o PIP NAO esta no ar', m['b1'] - 4.5, m['ab2'] - 0.05, F, None)
    confere_pip('ligado depois de reabrir, volta como foi salvo: Slides, em cima a esquerda, Grande', m['b2'] + 0.3, m['b3'] - 0.05, F, P, 'cima esquerda', 40)
elif m['modo'] == 'vinheta':
    A, B = 'Palco aberto', 'Plateia'
    def troca(rotulo, antes, clique, fim, de, para, ponto_s):
        # A janela comeca na marca tirada ANTES de procurar o botao ("antes"), e nao 1 s antes da marca de depois do
        # clique: em maquina lenta essa segunda marca atrasa mais de 1 s e a vinheta ja estava na tela quando a janela
        # abria (rodada 52081820838: a vinheta apareceu 161 ms depois de "antes"). O que se confere e o mesmo; a janela
        # mais larga so pode achar MAIS coisa fora do lugar.
        desde = min(antes, clique - 1.0)
        esq = [(t, nome_da_cor(ponto(img, 160, 180))) for t, img in quadros if desde <= t <= fim]
        dirt = [(t, nome_da_cor(ponto(img, 480, 180))) for t, img in quadros if desde <= t <= fim]
        def trechos(l):
            r = []
            for t, c in l:
                if r and r[-1][0] == c: r[-1][2] = t
                else: r.append([c, t, t])
            return r
        te, td = trechos(esq), trechos(dirt)
        diz(f'  [{rotulo}] lado esquerdo (onde a vinheta e opaca): ' + ' -> '.join(f"{c} {f - i + 1 / fps:.2f} s" for c, i, f in te))
        diz(f'  [{rotulo}] lado direito (onde a vinheta e transparente): ' + ' -> '.join(f"{c} {f - i + 1 / fps:.2f} s" for c, i, f in td))
        ok_e = [x[0] for x in te] == [de, 'verde da vinheta', para]
        confere(f'[{rotulo}] a vinheta passa por cima: {de}, vinheta, {para}, sem nenhum quadro de outra coisa', ok_e, f'({[x[0] for x in te]})')
        # o PIP esta no ar (Slides, em cima a esquerda, Grande), dentro da metade opaca da vinheta: ela tem de cobrir o PIP
        xq, yq, wq, hq = caixa('cima esquerda', 40)
        tp = trechos([(t, nome_da_cor(ponto(img, xq + wq / 2, yq + hq / 2))) for t, img in quadros if desde <= t <= fim])
        diz(f'  [{rotulo}] no meio do quadrinho do PIP: ' + ' -> '.join(f"{c} {f - i + 1 / fps:.2f} s" for c, i, f in tp))
        confere(f'[{rotulo}] a vinheta cobre TUDO, inclusive o PIP: no quadrinho, Slides, vinheta, Slides', [x[0] for x in tp] == ['Slides', 'verde da vinheta', 'Slides'], f'({[x[0] for x in tp]})')
        ok_d = [x[0] for x in td] == [de, para]
        confere(f'[{rotulo}] por baixo da vinheta a cena troca uma vez so, sem quadro preto', ok_d, f'({[x[0] for x in td]})')
        if ok_e and ok_d:
            dura = te[1][2] - te[1][1] + 1 / fps
            confere(f'[{rotulo}] a vinheta toca inteira (2 s, com folga de 0,15 s)', 1.85 <= dura <= 2.15, f'({dura:.2f} s)')
            quando = td[1][1] - te[1][1]
            confere(f'[{rotulo}] a cena troca no ponto escolhido ({ponto_s:.1f} s depois do comeco da vinheta, com folga de 3 quadros)', abs(quando - ponto_s) <= 3.2 / fps + 1 / 30, f'({quando * 1000:.0f} ms)')
            confere(f'[{rotulo}] a cena troca COM a vinheta cobrindo a tela (a troca cai dentro do trecho verde)', te[1][1] < td[1][1] < te[1][2], f'(vinheta de {te[1][1] - antes:.2f} a {te[1][2] - antes:.2f} s; troca aos {td[1][1] - antes:.2f} s)')
            prog = faixa(1000, antes - 1.0, fim)
            confere(f'[{rotulo}] o som do programa NAO corta na troca (tom de 1 kHz presente em todas as janelas de 50 ms)', len(prog) > 40 and min(prog) > -20.0, f'({len(prog)} janelas; menor nivel {min(prog):.1f} dB, maior {max(prog):.1f} dB)' if prog else '(sem som)')
            vin = faixa(2500, te[1][1] + 0.2, te[1][2] - 0.2); fora = faixa(2500, antes - 1.0, antes - 0.1)
            confere(f'[{rotulo}] o som da vinheta sai junto com ela e nao antes', bool(vin) and bool(fora) and min(vin) > -30.0 and max(fora) < -60.0, f'(2,5 kHz durante a vinheta: de {min(vin):.1f} a {max(vin):.1f} dB; antes: {max(fora):.1f} dB)' if vin and fora else '(sem som)')
            diz(f"  [{rotulo}] primeiro quadro da vinheta: {(te[1][1] - antes) * 1000:.0f} ms depois de comecar a procurar o botao")
    troca('troca 1', m['av1'], m['v1'], m['av2'] - 1.5, A, B, 1.0)
    troca('troca 2', m['av2'], m['v2'], m['v3'], B, A, 0.5)
elif m['modo'] == 'pipvideo':
    F = 'Palco aberto'
    x, y, w, h = caixa('cima esquerda', 40)
    dentro = []; fora_ruim = 0; vistos = 0
    for t, img in quadros:
        if t < m['w1'] + 0.5 or t > m['w2']: continue
        vistos += 1
        dentro.append((t, nome_da_cor(ponto(img, x + w / 2, y + h / 2))))
        if nome_da_cor(ponto(img, 480, 270)) != F: fora_ruim += 1
    tr = []
    for t, c in dentro:
        if tr and tr[-1][0] == c: tr[-1][2] = t
        else: tr.append([c, t, t])
    diz('  dentro do quadrinho do PIP: ' + ' -> '.join(f"{c} {f - i + 1 / fps:.2f} s" for c, i, f in tr))
    so_video = all(c in ('vermelho', 'azul') for c, i, f in tr)
    inteiros = [f - i + 1 / fps for c, i, f in tr[1:-1]]
    confere('PIP com a lista de videos: o video ANDA dentro do quadrinho (troca de cor a cada segundo, nao fica parado)',
            so_video and len(tr) >= 4 and all(0.85 <= d <= 1.15 for d in inteiros),
            f'({len(tr)} trechos em {vistos} quadros; trechos inteiros de ' + (f'{min(inteiros):.2f} a {max(inteiros):.2f} s' if inteiros else '-') + ')')
    confere('fora do quadrinho o programa continua igual', vistos > 100 and fora_ruim == 0, f'({fora_ruim} quadros diferentes em {vistos})')
    n = nivel(m['w1'] + 0.5, m['w2'])
    confere('o som do video do PIP NAO entra na gravacao', n is not None and n < -60.0, f'({n:.1f} dB)' if n is not None else '(sem som para medir)')
    confere_pip('tirado do ar, o quadrinho some', m['w3'] + 0.3, m['w3'] + 1.8, F, None)
elif m['modo'] == 'apagada':
    F, P = 'Palco aberto', 'Slides'
    confere_pip('antes de apagar a fonte, o PIP estava no ar', m['d1'] - 2.5, m['d1'] - 0.05, F, P, 'cima esquerda', 40)
    confere_pip('com a fonte do PIP apagada, nada fica por cima do programa', m['d2'] + 1.0, m['d3'] - 0.05, F, None)
