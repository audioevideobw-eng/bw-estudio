# Confere, quadro a quadro da GRAVACAO (o que foi de verdade para o ar), o efeito de cada passo da janela Ajustar imagem (3.11a).
# Uso: python analisar-ajustar.py <gravacao.mkv> <marcas.json>
# O cartao de prova (1920x1080): fundo verde puro; quadrado branco no meio; retangulo vermelho a esquerda; azul a direita;
# canto de cima a esquerda branco; canto de baixo a direita magenta.
import json, sys
import numpy as np
import av

def diz(t): print(t, flush=True)
def confere(nome, ok, detalhe=''): diz(('[PASSOU] ' if ok else '[FALHOU] ') + nome + (' ' + detalhe if detalhe else ''))

def classe(rgb):
    r, g, b = [float(v) for v in rgb]
    if r > 190 and g > 190 and b > 190: return 'branco'
    if r < 45 and g < 45 and b < 45: return 'preto'
    if g > 140 and r < 110 and b < 110: return 'verde'
    if r > 140 and g < 100 and b < 100: return 'vermelho'
    if b > 140 and r < 100 and g < 100: return 'azul'
    if r > 140 and b > 140 and g < 110: return 'magenta'
    if abs(r - g) < 28 and abs(g - b) < 28: return 'cinza'
    return f'outra({r:.0f},{g:.0f},{b:.0f})'

# pontos, em coordenadas da tela de 1920x1080
PONTOS = {'meio': (960, 540), 'fundo': (960, 150), 'esq': (350, 540), 'dir': (1570, 540), 'canto1': (100, 100), 'canto2': (1820, 980),
          'meio-esq': (700, 540), 'borda-esq': (100, 540), 'borda-dir': (1820, 540)}
BASE = {'meio': 'branco', 'fundo': 'verde', 'esq': 'vermelho', 'dir': 'azul', 'canto1': 'branco', 'canto2': 'magenta', 'meio-esq': 'verde', 'borda-esq': 'verde', 'borda-dir': 'verde'}
VERDE = dict(BASE, **{'fundo': 'preto', 'meio-esq': 'preto', 'borda-esq': 'preto', 'borda-dir': 'preto'})
# zoom de 200% no meio, com o verde recortado: o quadrado branco cresce; os cantos saem do quadro
# (o ponto 'fundo', em y=150, com zoom de 200% cai em y=345 da imagem: dentro do quadrado branco, que vai de 340 a 740)
ZOOM = {'meio': 'branco', 'meio-esq': 'branco', 'canto1': 'preto', 'canto2': 'preto', 'fundo': 'branco', 'borda-esq': 'preto', 'borda-dir': 'preto'}
# zoom de 200% todo para a esquerda: o retangulo vermelho vem para perto do meio
ZOOM_ESQ = {'meio-esq': 'vermelho', 'borda-esq': 'preto', 'fundo': 'preto'}
# sem cor (saturacao -100) e sem recorte: tudo cinza ou branco
# 'neutro' = sem cor nenhuma (cinza ou branco): o verde puro sem saturacao vira um cinza bem claro
SEM_COR = {'meio': 'branco', 'fundo': 'neutro', 'esq': 'neutro', 'dir': 'neutro', 'canto1': 'branco', 'canto2': 'neutro'}
# 40% cortado a esquerda, sem zoom: a imagem fica mais estreita no meio da tela, com faixa preta dos dois lados
CORTE = {'borda-esq': 'preto', 'borda-dir': 'preto', 'meio': 'verde', 'fundo': 'verde'}
ESPERADO = {
    'antes de tudo': BASE,
    'verde escolhido, SEM aplicar': BASE,
    'verde aplicado': VERDE,
    'zoom 200 escolhido, SEM aplicar': VERDE,
    'zoom 200 aplicado': ZOOM,
    'zoom para a esquerda aplicado': ZOOM_ESQ,
    'voltar ao original, SEM aplicar': ZOOM_ESQ,
    'original aplicado': BASE,
    'sem cor aplicado': SEM_COR,
    'corte de 40% a esquerda aplicado': CORTE,
    'zoom 300 escolhido e janela fechada SEM aplicar': CORTE,
    'depois de cortar para outra cena e voltar': CORTE,
    'programa aberto de novo': CORTE,
}

gravacao, arq = sys.argv[1], sys.argv[2]
tudo = json.load(open(arq, encoding='utf-8-sig'))
marcas = tudo['marcas']
faixas = tudo.get('faixas') or []
quadros = {}
with av.open(gravacao) as c:
    v = c.streams.video[0]
    alvo = sorted((m['t'], m['nome']) for m in marcas)
    k = 0
    for q in c.decode(v):
        if k >= len(alvo): break
        t = float(q.pts * v.time_base)
        if t >= alvo[k][0]:
            quadros[alvo[k][1]] = (t, q.to_ndarray(format='rgb24'))
            k += 1
diz(f'  gravacao: {len(quadros)} de {len(marcas)} quadros achados')
for m in marcas:
    nome = m['nome']
    if nome not in quadros:
        confere(f'{nome}: quadro existe na gravacao', False); continue
    t, img = quadros[nome]
    h, w = img.shape[:2]
    esperado = ESPERADO[nome]
    visto = {}
    for p, cor in esperado.items():
        x, y = PONTOS[p]; px, py = int(x * w / 1920), int(y * h / 1080)
        visto[p] = classe(img[max(0, py - 3):py + 4, max(0, px - 3):px + 4].reshape(-1, 3).mean(axis=0))
    erradas = {p: (visto[p], cor) for p, cor in esperado.items() if not (visto[p] == cor or (cor == 'neutro' and visto[p] in ('cinza', 'branco')))}
    confere(f'no ar, {nome}', not erradas, '(' + ', '.join(f'{p}: {visto[p]}' for p in esperado) + ')' + ('' if not erradas else '  ESPERADO: ' + ', '.join(f'{p}: {c[1]}' for p, c in erradas.items())))

# faixas: TODOS os quadros de um trecho. O verde do cartao nao pode faltar em nenhum (nem por um quadro).
for fx in faixas:
    olhados = 0; ruins = []; vistos = set()
    with av.open(gravacao) as c:
        v = c.streams.video[0]
        for q in c.decode(v):
            t = float(q.pts * v.time_base)
            if t < fx['de']: continue
            if t > fx['ate']: break
            img = q.to_ndarray(format='rgb24'); h, w = img.shape[:2]
            olhados += 1
            for p in ('fundo', 'borda-esq', 'borda-dir', 'meio-esq'):
                x, y = PONTOS[p]; px, py = int(x * w / 1920), int(y * h / 1080)
                r, g, b = [float(k) for k in img[max(0, py - 3):py + 4, max(0, px - 3):px + 4].reshape(-1, 3).mean(axis=0)]
                # "o verde esta la": verde forte, com ou sem a cor mexida (com saturacao -30 o verde puro vira 114,238,115).
                # Recortado, o ponto ficaria preto (0,0,0).
                if not (g > 140 and g - max(r, b) > 60):
                    ruins.append((round(t, 3), p, f'{r:.0f},{g:.0f},{b:.0f}')); break
                vistos.add((int(r) // 8, int(g) // 8, int(b) // 8))
    dur = fx['ate'] - fx['de']
    # a prova so vale se a cor mudou de verdade no ar durante o trecho (dois verdes diferentes vistos)
    confere(f"no ar, {fx['nome']}: a cor mudou de verdade (mais de um verde visto)", len(vistos) >= 2, f'({len(vistos)} verdes diferentes)')
    confere(f"no ar, {fx['nome']}: o verde esta la em TODOS os quadros", olhados >= dur * 50 and not ruins,
            f"({olhados} quadros olhados em {dur:.0f} s, {len(ruins)} sem o verde" + (': ' + ', '.join(f'{r[0]}s {r[1]}={r[2]}' for r in ruins[:5]) if ruins else '') + ')')
