# Prova da 3.16 (GC): le da GRAVACAO o que foi para o ar, quadro a quadro. Os tempos saem da gravacao, nao do relogio da prova.
# Uso: python analisar-gc.py <gravacao.mkv> <modo> <cenas-de-exemplo.json> [esperado]
#      python analisar-gc.py arte <pasta>          (cria as 6 artes de prova e o logo)
# A tela da prova tem 1280x720 e a gravacao 640x360: cada ponto da gravacao vale 2 da tela.
import json, sys, struct, zlib, os
import numpy as np

def diz(t): print(t, flush=True)
def confere(nome, ok, detalhe=''): diz(('[PASSOU] ' if ok else '[FALHOU] ') + nome + (' ' + detalhe if detalhe else ''))

# Onde fica cada arte (pontos da gravacao): numeros 3 a 8
ARTES = {3: (10, 20, 150, 100), 4: (170, 20, 310, 100), 5: (10, 130, 150, 210), 6: (170, 130, 310, 210), 7: (330, 130, 470, 210), 8: (490, 130, 630, 210)}

def png(caminho, w, h, caixa, alfa):
    """PNG escrito na mao: retangulo magenta opaco em 'caixa'; o resto transparente (alfa) ou nao existe (sem alfa)"""
    x0, y0, x1, y1 = caixa
    if alfa:
        vazio = b'\x00\x00\x00\x00'; cheio = bytes((255, 0, 255, 255))
        fora = b'\x00' + vazio * w
        dentro = b'\x00' + vazio * x0 + cheio * (x1 - x0) + vazio * (w - x1)
        dados = fora * y0 + dentro * (y1 - y0) + fora * (h - y1); tipo = 6
    else:
        dados = (b'\x00' + bytes((255, 0, 255)) * w) * h; tipo = 2
    def pedaco(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(caminho, 'wb').write(b'\x89PNG\r\n\x1a\n' + pedaco(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, tipo, 0, 0, 0)) + pedaco(b'IDAT', zlib.compress(dados)) + pedaco(b'IEND', b''))

if sys.argv[1] == 'arte':
    pasta = sys.argv[2]
    for n, caixa in ARTES.items(): png(os.path.join(pasta, f'arte-{n}.png'), 640, 360, caixa, True)
    png(os.path.join(pasta, 'logo-de-prova.png'), 400, 200, (0, 0, 400, 200), False)
    sys.exit(0)

import av
gravacao, modo, cenas = sys.argv[1], sys.argv[2], sys.argv[3]
ev = json.load(open(cenas, encoding='utf-8-sig'))
cores = {s['name']: s['settings']['color'] for s in ev['sources'] if s['id'] == 'color_source'}
n0 = cores[[s for s in ev['sources'] if s['name'] == 'Palco aberto'][0]['settings']['items'][0]['name']]
FUNDO = np.array((n0 & 255, (n0 >> 8) & 255, (n0 >> 16) & 255), dtype=np.float32)
BARRA = np.array((16, 20, 28), dtype=np.float32); AMBAR = np.array((255, 181, 71), dtype=np.float32); MAGENTA = np.array((255, 0, 255), dtype=np.float32)
def perto(rgb, cor, folga=40): return float(np.abs(rgb - cor).max()) <= folga
def media(img, x, y): return img[int(y) - 1:int(y) + 2, int(x) - 1:int(x) + 2].reshape(-1, 3).astype(np.float32).mean(axis=0)
def brancos(img, x0, y0, x1, y1, corte=170): return int((img[int(y0):int(y1), int(x0):int(x1)].min(axis=2) > corte).sum())
def estranhos(img, x0, y0, x1, y1):
    """pontos que NAO sao o fundo do programa (qualquer coisa por cima dele)"""
    return int((np.abs(img[int(y0):int(y1), int(x0):int(x1)].astype(np.float32) - FUNDO).max(axis=2) > 60).sum())

# Barra (modelo 0): x de 32 a 326,4; y de 280,8 a 334,8. Faixa inteira (modelo 1): x de 0 a 640; y de 288 a 338,4.
SONDAS = {1: ((322, 320), BARRA), 2: ((572, 43), MAGENTA)}
for n, (x0, y0, x1, y1) in ARTES.items(): SONDAS[n] = (((x0 + x1) / 2, (y0 + y1) / 2), MAGENTA)
NOME = (44, 283, 318, 311); CARGO = (44, 312, 318, 333)
dFundoBarra = float(np.abs(FUNDO - BARRA).max())

linhas = []   # uma por quadro: tempo, ligado[1..8], topo da barra, mistura, brancos do nome, do cargo, de fora, faixa inteira
with av.open(gravacao) as c:
    v = c.streams.video[0]; fps = float(v.average_rate)
    for q in c.decode(v):
        img = q.to_ndarray(format='rgb24'); t = float(q.pts * v.time_base)
        lig = {n: perto(media(img, *p), cor) for n, (p, cor) in SONDAS.items()}
        col = img[200:360, 321:324].astype(np.float32).mean(axis=1)            # coluna x=322, do y 200 ao fim
        eBarra = np.abs(col - BARRA).max(axis=1) <= 40
        topo = int(200 + np.argmax(eBarra)) if eBarra.any() else -1
        mist = float(np.abs(media(img, 322, 320) - FUNDO).max()) / max(dFundoBarra, 1.0)
        fora = estranhos(img, 332, 270, 640, 345) + estranhos(img, 0, 236, 640, 276) + estranhos(img, 0, 340, 640, 360)   # a direita, acima e abaixo da Barra
        inteira = perto(media(img, 630, 300), BARRA) and perto(media(img, 630, 334), BARRA) and perto(media(img, 4, 312), AMBAR) and not perto(media(img, 630, 282), BARRA) and not perto(media(img, 630, 344), BARRA)
        linhas.append((t, lig, topo, mist, brancos(img, *NOME), brancos(img, *CARGO), fora, inteira, brancos(img, 60, 290, 600, 336, 120), brancos(img, 40, 283, 322, 334, 120)))
diz(f'  gravacao a {fps:.0f} quadros por segundo, {len(linhas)} quadros, {linhas[-1][0] - linhas[0][0]:.1f} s')

def trechos(sinal, minimo=6):
    """lista de (inicio, fim) em segundos em que o sinal ficou ligado por pelo menos 'minimo' quadros seguidos"""
    saida = []; ini = None
    for i, s in enumerate(sinal + [False]):
        if s and ini is None: ini = i
        if not s and ini is not None:
            if i - ini >= minimo: saida.append((linhas[ini][0], linhas[i - 1][0], ini, i - 1))
            ini = None
    return saida
def dos(n): return trechos([l[1][n] for l in linhas])
def texto(ts): return ', '.join(f'{a:.2f}-{b:.2f} s' for a, b, _, _ in ts) or 'nenhum'

if modo in ('numeros', 'shift'):
    # cada numero entra e sai uma vez, na ordem de 1 a 8, um de cada vez; (numeros) depois 1 e 5 ficam juntos no ar
    por = {n: dos(n) for n in range(1, 9)}
    for n in range(1, 9):
        esperados = 2 if (modo == 'numeros' and n in (1, 5)) else 1
        ts = por[n]
        confere(f'numero {n}: entrou e saiu do ar ({"duas vezes: sozinho e junto com o outro" if esperados == 2 else "uma vez"})', len(ts) == esperados and all(1.0 <= b - a <= 9.0 for a, b, _, _ in ts), f'(no ar em: {texto(ts)})')
    primeiros = [por[n][0] for n in range(1, 9) if por[n]]
    emOrdem = len(primeiros) == 8 and all(primeiros[i][1] < primeiros[i + 1][0] for i in range(7))
    confere('na primeira volta, um de cada vez e na ordem de 1 a 8 (cada um sai antes de o seguinte entrar)', emOrdem)
    if modo == 'numeros':
        junto = 0.0
        if len(por[1]) == 2 and len(por[5]) == 2:
            junto = min(por[1][1][1], por[5][1][1]) - max(por[1][1][0], por[5][1][0])
        confere('dois GC ao mesmo tempo: o nome (1) e a arte do numero 5 ficaram juntos no ar por mais de 1,5 s', junto >= 1.5, f'({junto:.2f} s juntos)')
    else:
        diz('  (a tecla 3 SEM Shift foi apertada no fim: se ela ligasse o overlay, o numero 3 teria entrado duas vezes)')

elif modo == 'nada':
    ligados = {n: texto(dos(n)) for n in range(1, 9) if dos(n)}
    confere('nada por cima do programa em nenhum dos 8 numeros', not ligados and len(linhas) >= 40, f'({len(linhas)} quadros olhados; ligados: {ligados or "nenhum"})')

elif modo == 'tempo':
    ts = dos(1)
    dur = ts[0][1] - ts[0][0] if ts else 0.0
    confere('tempo no ar de 8 segundos: o nome entrou uma vez e saiu SOZINHO', len(ts) == 1, f'(no ar em: {texto(ts)})')
    confere('medido na gravacao: ficou inteiro no ar entre 7,6 e 8,6 s (8 s contados do toque; a entrada e a saida levam 0,3 s cada)', 7.6 <= dur <= 8.6, f'({dur:.2f} s)')

elif modo == 'entradas':
    # tres vezes no ar: Deslizar, Fusao, Seco. "Presente" = qualquer sinal da barra (um pedaco dela, ou a cor ja mudando)
    presente = [(l[2] >= 0) or (l[3] > 0.06) for l in linhas]
    eps = trechos(presente)
    confere('o nome entrou e saiu tres vezes (Deslizar, Fusão, Seco)', len(eps) == 3, f'({texto(eps)})')
    def bordas(ep):
        a, b = ep[2], ep[3]
        noLugar = [i for i in range(a, b + 1) if linhas[i][2] != -1 and abs(linhas[i][2] - 281) <= 2 and linhas[i][3] > 0.94]
        if not noLugar: return None
        return (a, noLugar[0], noLugar[-1], b)
    nomes = ['Deslizar', 'Fusão', 'Seco']
    for k, ep in enumerate(eps[:3]):
        bd = bordas(ep)
        if not bd: confere(f'{nomes[k]}: a barra chegou ao lugar', False); continue
        a, c1, c2, b = bd
        tEntra = linhas[c1][0] - linhas[a][0]; tSai = linhas[b][0] - linhas[c2][0]
        topoE = [linhas[i][2] for i in range(a, c1 + 1) if linhas[i][2] >= 0]; topoS = [linhas[i][2] for i in range(c2, b + 1) if linhas[i][2] >= 0]
        mistE = [linhas[i][3] for i in range(a, c1 + 1)]; mistS = [linhas[i][3] for i in range(c2, b + 1)]
        if k == 0:
            sobe = all(topoE[i] >= topoE[i + 1] for i in range(len(topoE) - 1)); desce = all(topoS[i] <= topoS[i + 1] for i in range(len(topoS) - 1))
            confere('Deslizar, entrada: a barra sobe de baixo da tela ate o lugar, sem voltar, em 0,2 a 0,45 s', sobe and len(set(topoE)) >= 5 and 0.2 <= tEntra <= 0.45, f'({tEntra:.2f} s; {len(set(topoE))} alturas diferentes, de {max(topoE) if topoE else "?"} a {min(topoE) if topoE else "?"})')
            confere('Deslizar, saida: a barra desce ate sumir, sem voltar, em 0,2 a 0,45 s', desce and len(set(topoS)) >= 5 and 0.2 <= tSai <= 0.45, f'({tSai:.2f} s; {len(set(topoS))} alturas diferentes)')
        elif k == 1:
            meiosE = len(set(round(m, 2) for m in mistE if 0.08 < m < 0.92)); meiosS = len(set(round(m, 2) for m in mistS if 0.08 < m < 0.92))
            parada = all(abs(t - 281) <= 2 for t in topoE + topoS)
            cresce = all(mistE[i] <= mistE[i + 1] + 0.03 for i in range(len(mistE) - 1)); cai = all(mistS[i] + 0.03 >= mistS[i + 1] for i in range(len(mistS) - 1))
            # o que cada parte da conferencia deu vai escrito, para a falha dizer qual foi (o criterio e o mesmo)
            passos = lambda ms: ' '.join(f'{m:.2f}' for m in ms)
            confere('Fusão, entrada: a barra aparece aos poucos no lugar (sem se mexer), em 0,2 a 0,45 s', cresce and meiosE >= 5 and parada and 0.2 <= tEntra <= 0.45, f'({tEntra:.2f} s; {meiosE} graus de transparencia no meio; so cresce: {"sim" if cresce else "NAO"}; parada no lugar: {"sim" if parada else "NAO"}; alturas vistas: {sorted(set(topoE + topoS))}; passos: {passos(mistE)})')
            confere('Fusão, saida: a barra some aos poucos, em 0,2 a 0,45 s', cai and meiosS >= 5 and 0.2 <= tSai <= 0.45, f'({tSai:.2f} s; {meiosS} graus de transparencia no meio; so cai: {"sim" if cai else "NAO"}; passos: {passos(mistS)})')
        else:
            confere('Seco: entra e sai de uma vez (no maximo 2 quadros de passagem em cada ponta)', (c1 - a) <= 2 and (b - c2) <= 2, f'(entrada {c1 - a} quadros, saida {b - c2} quadros)')
        confere(f'{nomes[k]}: ficou inteira no ar por mais de 1 s entre a entrada e a saida', linhas[c2][0] - linhas[c1][0] >= 1.0, f'({linhas[c2][0] - linhas[c1][0]:.2f} s)')

elif modo == 'troca':
    ts = dos(1)
    confere('o nome ficou no ar uma vez so durante as trocas (a barra nao piscou)', len(ts) == 1, f'({texto(ts)})')
    if ts:
        a, b = ts[0][2] + 30, ts[0][3] - 30          # meio segundo de folga em cada ponta (entrada e saida)
        par = [(linhas[i][4], linhas[i][5]) for i in range(a, b + 1)]
        A = tuple(int(np.median([p[j] for p in par[:20]])) for j in (0, 1))
        cheios = [p for p in par if p[0] + p[1] > 30 and not (abs(p[0] - A[0]) <= max(12, 0.06 * A[0]) and abs(p[1] - A[1]) <= max(12, 0.06 * A[1]))]
        B = tuple(int(np.median([p[j] for p in cheios])) for j in (0, 1)) if cheios else (0, 0)
        def igual(p, r): return abs(p[0] - r[0]) <= max(12, 0.06 * r[0]) and abs(p[1] - r[1]) <= max(12, 0.06 * r[1])
        nA = sum(1 for p in par if igual(p, A)); nB = sum(1 for p in par if igual(p, B)); nV = sum(1 for p in par if p[0] <= 4 and p[1] <= 4)
        ruins = [(round(linhas[a + i][0], 2), p) for i, p in enumerate(par) if not igual(p, A) and not igual(p, B) and not (p[0] <= 4 and p[1] <= 4)]
        ordem = [('A' if igual(p, A) else 'B') for p in par if igual(p, A) or igual(p, B)]
        trocas = sum(1 for i in range(1, len(ordem)) if ordem[i] != ordem[i - 1])
        confere('as duas pessoas sao bem diferentes na tela (nome e cargo de tamanhos diferentes)', abs(A[0] - B[0]) > 60 and abs(A[1] - B[1]) > 40 and min(A) > 40 and min(B) > 20, f'(pontos brancos nome/cargo: pessoa 1 = {A}, pessoa 2 = {B})')
        confere('trocar a pessoa com o GC no ar: em NENHUM quadro aparece nome de uma com cargo da outra, nem texto pela metade', not ruins and nA >= 30 and nB >= 30, f'({len(par)} quadros olhados: {nA} com a pessoa 1, {nB} com a pessoa 2, {nV} so com a barra, {len(ruins)} misturados' + (f'; primeiro: {ruins[0]}' if ruins else '') + ')')
        confere('houve pelo menos 3 trocas no ar', trocas >= 3, f'({trocas} trocas vistas)')

elif modo == 'comprido':
    # primeira vez: modelo Barra com nome de 80 letras; segunda: Faixa inteira com o mesmo nome
    presente = [(l[2] >= 0) for l in linhas]
    eps = trechos(presente, 30)
    confere('o nome comprido foi ao ar duas vezes (Barra e Faixa inteira)', len(eps) == 2, f'({texto(eps)})')
    if len(eps) >= 1:
        a, b = eps[0][2] + 30, eps[0][3] - 30
        nomeB = [linhas[i][9] for i in range(a, b + 1)]; foraB = [linhas[i][6] for i in range(a, b + 1)]
        confere('Barra, nome de 80 letras: ha letras dentro da barra', len(nomeB) >= 30 and min(nomeB) > 25, f'(de {min(nomeB) if nomeB else 0} a {max(nomeB) if nomeB else 0} pontos claros dentro da barra)')
        confere('Barra, nome de 80 letras: NENHUM ponto fora da barra (a direita, acima ou abaixo)', len(foraB) >= 30 and max(foraB) <= 2, f'(no maximo {max(foraB) if foraB else "?"} pontos diferentes do fundo, em {len(foraB)} quadros)')
        confere('Barra: a barra esta no lugar e nao e a faixa inteira', all(linhas[i][1][1] and not linhas[i][7] for i in range(a, b + 1)))
    if len(eps) >= 2:
        a, b = eps[1][2] + 30, eps[1][3] - 30
        inteiras = [linhas[i][7] for i in range(a, b + 1)]; letras = [linhas[i][8] for i in range(a, b + 1)]
        confere('Faixa inteira: a barra vai de um lado ao outro da tela, com a faixa ambar na esquerda', len(inteiras) >= 30 and all(inteiras), f'({sum(inteiras)} de {len(inteiras)} quadros)')
        confere('Faixa inteira, nome de 80 letras: ha letras dentro da faixa', len(letras) >= 30 and min(letras) > 100, f'(de {min(letras) if letras else 0} a {max(letras) if letras else 0} pontos brancos)')
else:
    confere(f'modo conhecido ({modo})', False)
