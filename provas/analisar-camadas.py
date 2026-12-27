# Prova da 3.2: le da GRAVACAO o nome e cargo, o logo e o cronometro que foram para o ar, quadro a quadro.
# Uso: python analisar-camadas.py <gravacao.mkv> <marcas.json> <cenas-de-exemplo.json>
#      python analisar-camadas.py logo <arquivo.png>      (so cria o logo de prova)
# A tela da prova tem 1280x720 e a gravacao 640x360: cada ponto da gravacao vale 2 da tela.
import json, sys, struct, zlib
import numpy as np

def diz(t): print(t, flush=True)
def confere(nome, ok, detalhe=''): diz(('[PASSOU] ' if ok else '[FALHOU] ') + nome + (' ' + detalhe if detalhe else ''))

if sys.argv[1] == 'logo':
    # PNG de 400x200, magenta opaco, escrito na mao (sem biblioteca de imagem)
    w, h = 400, 200
    linha = b'\x00' + bytes((255, 0, 255)) * w
    def pedaco(tipo, dados): return struct.pack('>I', len(dados)) + tipo + dados + struct.pack('>I', zlib.crc32(tipo + dados) & 0xffffffff)
    open(sys.argv[2], 'wb').write(b'\x89PNG\r\n\x1a\n' + pedaco(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + pedaco(b'IDAT', zlib.compress(linha * h)) + pedaco(b'IEND', b''))
    sys.exit(0)

import av
gravacao, arq, cenas = sys.argv[1], sys.argv[2], sys.argv[3]
m = json.load(open(arq, encoding='utf-8-sig'))
ev = json.load(open(cenas, encoding='utf-8-sig'))
cores = {s['name']: s['settings']['color'] for s in ev['sources'] if s['id'] == 'color_source'}
n0 = cores[[s for s in ev['sources'] if s['name'] == 'Palco aberto'][0]['settings']['items'][0]['name']]
USADAS = {'fundo': (n0 & 255, (n0 >> 8) & 255, (n0 >> 16) & 255), 'barra': (16, 20, 28), 'ambar': (255, 181, 71), 'magenta': (255, 0, 255), 'branco': (255, 255, 255)}
def nome(rgb):
    d = lambda a: max(abs(float(p) - float(q)) for p, q in zip(rgb, a))
    k = min(USADAS, key=lambda k: d(USADAS[k]))
    return k if d(USADAS[k]) <= 40 else 'outra (%d,%d,%d)' % tuple(int(v) for v in rgb)
quadros = []
with av.open(gravacao) as c:
    v = c.streams.video[0]; fps = float(v.average_rate)
    for q in c.decode(v): quadros.append((float(q.pts * v.time_base), q.to_ndarray(format='rgb24')))
diz(f'  gravacao a {fps:.0f} quadros por segundo, {len(quadros)} quadros')
def pt(img, x, y): return nome(img[int(y) - 1:int(y) + 2, int(x) - 1:int(x) + 2].reshape(-1, 3).mean(axis=0))
def brancos(img, x0, y0, x1, y1):
    r = img[int(y0):int(y1), int(x0):int(x1)].astype(np.int16)
    return (r.min(axis=2) > 170)
def trecho(de, ate): return [(t, img) for t, img in quadros if de <= t <= ate]
def todos(rotulo, de, ate, pontos, minimo=30):
    """em todos os quadros do trecho, cada ponto tem a cor esperada"""
    qs = trecho(de, ate); ruins = []
    for t, img in qs:
        for (x, y), esp in pontos:
            achou = pt(img, x, y)
            if achou != esp: ruins.append((round(t, 2), (x, y), achou, esp)); break
    confere(rotulo, len(qs) >= minimo and not ruins, f'({len(qs)} quadros olhados, {len(ruins)} fora do esperado' + (f'; primeiro: {ruins[0]}' if ruins else '') + ')')
    return qs

# Lugares (pontos da gravacao). Barra do nome: x de 32 a 326,4; y de 280,8 a 334,8. Faixa ambar: x de 32 a 37,1.
BARRA = [((322, 331), 'barra'), ((322, 284), 'barra'), ((34.5, 308), 'ambar'), ((300, 274), 'fundo'), ((333, 308), 'fundo'), ((300, 341), 'fundo'), ((26, 308), 'fundo')]
SEM_BARRA = [((322, 331), 'fundo'), ((34.5, 308), 'fundo'), ((180, 300), 'fundo'), ((180, 322), 'fundo')]
NOME = (44, 283, 318, 311); CARGO = (44, 312, 318, 333)

if m['modo'] == 'nome':
    # Desde a 3.16 (GC) o nome entra e sai DESLIZANDO em 0,3 s, e a troca de pessoa apaga o texto por uns quadros.
    # Por isso as horas da chegada, da troca e da saida saem da GRAVACAO, e nao do relogio do roteiro (que depende de
    # quanto a maquina demora para atender o toque). As marcas "a" do roteiro (tiradas ANTES de cada toque) so dizem
    # a partir de quando procurar. O que se confere em cada trecho e o mesmo de antes.
    def no_lugar(img): return all(pt(img, x, y) == esp for (x, y), esp in BARRA)
    def sem_nada(img): return all(pt(img, x, y) == esp for (x, y), esp in SEM_BARRA)
    todos('antes de ligar, nada por cima do programa', m['a1'] - 2.5, m['a1'] - 0.05, SEM_BARRA)
    est = [(t, 'B' if no_lugar(img) else ('N' if sem_nada(img) else '?')) for t, img in quadros if t >= m['a1'] - 0.05]
    comBarra = [t for t, e in est if e == 'B']
    confere('o nome chegou ao lugar depois do toque de por no ar', bool(comBarra))
    if comBarra:
        chegou, saiu = comBarra[0], comBarra[-1]
        antes = [t for t, e in est if e == 'N' and t < chegou]; depois = [t for t, e in est if e == 'N' and t > saiu]
        passagemE = chegou - (antes[-1] if antes else m['a1']); passagemS = (depois[0] - saiu) if depois else 99.0
        confere('a entrada (deslizando) leva no maximo 0,5 s do primeiro sinal ate o lugar, e a saida tambem', passagemE <= 0.5 and passagemS <= 0.5, f'(entrada {passagemE:.2f} s, saida {passagemS:.2f} s; chegou {chegou - m["a1"]:.2f} s depois da marca do toque, que inclui a procura do botao)')
        confere('a barra so sai depois do toque de tirar do ar', saiu >= m['a3'] - 0.05, f'(saiu aos {saiu:.2f} s; toque de tirar aos {m["a3"]:.2f} s)')
        q1 = todos('nome no ar: barra escura com a faixa ambar no lugar certo (a 6 pontos da tela), e o programa em volta', chegou, m['a2'] - 0.05, BARRA)
        qt = todos('trocar de pessoa com o nome no ar: a barra continua no lugar', m['a2'], m['a3'] - 0.05, BARRA)
        if q1 and qt:
            # as letras so sao comparadas depois que a barra PAROU: os pontos da barra ja batem um pouco antes do fim
            # do deslize (ela chega desacelerando), e nesses ultimos quadros o texto ainda anda 1 ou 2 pontos
            # (rodadas 52083235948 e 52083415134: nome de 594 a 611 pontos). 0,3 s e o tempo inteiro da entrada.
            parado = [(t, img) for t, img in q1 if t >= chegou + 0.3]
            n1 = [int(brancos(img, *NOME).sum()) for t, img in parado]; c1 = [int(brancos(img, *CARGO).sum()) for t, img in parado]
            confere('pessoa 1 (com cargo): ha letras brancas na linha do nome e na linha do cargo, iguais em todos os quadros', len(parado) >= 30 and min(n1) > 60 and min(c1) > 40 and max(n1) - min(n1) <= 12 and max(c1) - min(c1) <= 12, f'(pontos brancos: nome de {min(n1)} a {max(n1)}; cargo de {min(c1)} a {max(c1)}; {len(parado)} quadros com a barra parada)')
            # a troca, lida da gravacao: o primeiro quadro em que as letras deixam de ser as da pessoa 1
            base = (int(np.median(n1)), int(np.median(c1)))
            mudou = [t for t, img in qt if abs(int(brancos(img, *NOME).sum()) - base[0]) > 12 or abs(int(brancos(img, *CARGO).sum()) - base[1]) > 12]
            confere('a troca de pessoa aparece na gravacao', bool(mudou))
            if mudou:
                q2 = [(t, img) for t, img in qt if t >= mudou[0] + 0.3]
                n2 = [int(brancos(img, *NOME).sum()) for t, img in q2]; c2 = [int(brancos(img, *CARGO).sum()) for t, img in q2]
                dif = int((brancos(q1[-1][1], 40, 281, 322, 334) ^ brancos(q2[-1][1], 40, 281, 322, 334)).sum()) if q2 else 0
                confere('pessoa 2 (sem cargo): as letras mudaram e ha um nome so, sem linha de cargo embaixo', len(q2) >= 30 and dif > 80 and min(n2) + min(c2) > 60, f'({dif} pontos diferentes entre as duas pessoas; pessoa 2: de {min(n2) + min(c2) if q2 else 0} a {max(n2) + max(c2) if q2 else 0} pontos brancos na barra, em {len(q2)} quadros a partir de 0,3 s depois da troca)')
        if depois:
            todos('tirar do ar: nada por cima do programa', depois[0], m['m4'] - 0.05, SEM_BARRA)
        else:
            confere('tirar do ar: nada por cima do programa', False, '(a barra nao saiu)')
elif m['modo'] == 'logo':
    # logo de 400x200 numa caixa de 15% da tela (192x108): fica com 192x96, encostado no canto. Em cima a direita:
    # x de 524,8 a 620,8 e y de 19,2 a 67,2 (pontos da gravacao). Embaixo a esquerda: x de 19,2 a 115,2 e y de 292,8 a 340,8.
    def caixa(x0, y0, x1, y1): return [(((x0 + x1) / 2, (y0 + y1) / 2), 'magenta'), ((x0 + 4, y0 + 4), 'magenta'), ((x1 - 4, y1 - 4), 'magenta'), ((x0 - 5, (y0 + y1) / 2), 'fundo'), (((x0 + x1) / 2, y0 - 5), 'fundo'), (((x0 + x1) / 2, y1 + 5), 'fundo')]
    CD = caixa(524.8, 19.2, 620.8, 67.2); EB = caixa(19.2, 292.8, 115.2, 340.8)
    NADA = [((572, 43), 'fundo'), ((67, 317), 'fundo'), ((320, 30), 'fundo')]
    todos('antes de ligar, nada por cima do programa', m['b1a'] - 2.5, m['b1a'] - 0.05, NADA)
    todos('logo no ar em cima a direita, medio (15%): no lugar e no tamanho certos, a 8 pontos da tela', m['b1'] + 0.3, m['b2a'] - 0.05, CD + [((67, 317), 'fundo')])
    todos('trocar de canto com o logo no ar: embaixo a esquerda, e o canto antigo volta a ser o programa', m['b2'] + 0.3, m['b3a'] - 0.05, EB + [((572, 43), 'fundo')])
    todos('tirar do ar: nenhum quadro com logo', m['b3'] + 0.3, m['b4'] - 0.05, NADA)
elif m['modo'] == 'crono':
    # caixa do cronometro: x de 268,8 a 371,2; y de 14,4 a 46,8 (pontos da gravacao)
    CX = [((272, 17), 'barra'), ((368, 44), 'barra'), ((262, 30), 'fundo'), ((378, 30), 'fundo'), ((320, 53), 'fundo')]
    NADA = [((272, 17), 'fundo'), ((320, 30), 'fundo'), ((368, 44), 'fundo')]
    todos('antes de ligar, nada por cima do programa', m['c1a'] - 2.5, m['c1a'] - 0.05, NADA)
    todos('cronometro no ar: caixa escura no alto, no meio, no lugar certo', m['c1'] + 0.3, m['c4a'] - 0.05, CX, 300)
    def mudancas(de, ate):
        qs = trecho(de, ate); k = 0; ant = None; inst = []
        for t, img in qs:
            b = brancos(img, 270, 16, 370, 46)
            if ant is not None and int((b ^ ant).sum()) > 6: k += 1; inst.append(t)
            ant = b
        return k, len(qs), inst, (int(ant.sum()) if ant is not None else 0)
    k0, n0q, _, b0 = mudancas(m['c1'] + 0.3, m['c2a'] - 0.05)
    confere('parado em 01:00, os numeros estao la e nao mudam', k0 == 0 and b0 > 40, f'({k0} mudancas em {n0q} quadros; {b0} pontos brancos)')
    k1, n1q, inst, _ = mudancas(m['c2a'], m['c3'] + 0.2)
    passo = [round(b - a, 2) for a, b in zip(inst, inst[1:])]
    confere('contando, os numeros mudam uma vez por segundo', 5 <= k1 <= 8 and all(0.9 <= p <= 1.1 for p in passo), f'({k1} mudancas em {n1q / fps:.1f} s; intervalo entre elas: {passo})')
    k2, n2q, _, _ = mudancas(m['c3'] + 0.4, m['c4a'] - 0.05)
    confere('parado, os numeros nao mudam mais', k2 == 0 and n2q > 60, f'({k2} mudancas em {n2q} quadros)')
    todos('tirar do ar: nenhum quadro com cronometro', m['c4'] + 0.3, m['c5'] - 0.05, NADA)
else:
    todos('ao abrir o evento de novo, NADA volta no ar sozinho (fechou com nome e logo no ar)', 0.3, m['d1'] + 0.5,
          [((322, 331), 'fundo'), ((34.5, 308), 'fundo'), ((572, 43), 'fundo'), ((67, 317), 'fundo'), ((320, 30), 'fundo')], 100)
