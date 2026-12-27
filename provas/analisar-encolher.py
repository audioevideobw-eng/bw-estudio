# Mede, na GRAVACAO (o que foi de verdade para o ar), o tamanho do quadrado branco do cartao de prova em cada passo.
# "Encolher a borda" come a beirada do recorte: 100% = 2% da altura da tela do programa de cada lado.
# Na gravacao de 640 x 360: 50% = 3,6 pontos de cada lado (7,2 no total); 100% = 7,2 de cada lado (14,4 no total).
# Limites escritos ANTES de rodar: largura e altura dentro de 2 pontos da conta; os dois lados recuam igual (diferenca ate 1,5).
# Uso: python analisar-encolher.py <gravacao.mkv> <marcas.json> [largura_base,altura_base]
import json, sys
import numpy as np
import av

def diz(t): print(t, flush=True)
def confere(nome, ok, detalhe=''): diz(('[PASSOU] ' if ok else '[FALHOU] ') + nome + (' ' + detalhe if detalhe else ''))

def borda(linha, meio):
    """De onde ate onde vai o branco que passa pelo meio, com fracao de ponto (pela luz do ponto da beirada)."""
    luz = linha.astype(np.float32).min(axis=1) / 255.0
    if luz[meio] < 0.5: return None
    a = meio
    while a > 0 and luz[a - 1] >= 0.5: a -= 1
    b = meio
    while b < len(luz) - 1 and luz[b + 1] >= 0.5: b += 1
    esq = a - (luz[a - 1] if a > 0 else 0.0)
    dir_ = b + 1 + (luz[b + 1] if b < len(luz) - 1 else 0.0)
    return float(esq), float(dir_)

def fundo(img):
    h, w = img.shape[:2]
    r, g, b = [float(v) for v in img[int(h * 0.14), int(w * 0.5)]]
    if g > 140 and r < 110 and b < 110: return 'verde'
    if r < 45 and g < 45 and b < 45: return 'preto'
    return f'outra({r:.0f},{g:.0f},{b:.0f})'

# nome da marca -> (quanto encolhe no total, em fracao da altura da tela; fundo esperado)
ESPERADO = {
    'antes de tudo': (0.0, 'verde'),
    'verde aplicado, encolher 0': (0.0, 'preto'),
    'encolher 50 escolhido, SEM aplicar': (0.0, 'preto'),
    'encolher 50 aplicado': (0.02, 'preto'),
    'encolher 100 aplicado': (0.04, 'preto'),
    'ajuste guardado (nada muda no ar)': (0.04, 'preto'),
    'original aplicado': (0.0, 'verde'),
    'meu ajuste escolhido, SEM aplicar': (0.0, 'verde'),
    'meu ajuste aplicado': (0.04, 'preto'),
    'encolher 0 de novo': (0.0, 'preto'),
    'aberto de novo': (0.0, 'preto'),
    'aberto de novo: meu ajuste (encolher 50) aplicado': (0.02, 'preto'),
}

gravacao, arq = sys.argv[1], sys.argv[2]
base = None
if len(sys.argv) > 3 and ',' in sys.argv[3]:
    base = tuple(float(x) for x in sys.argv[3].split(','))
marcas = json.load(open(arq, encoding='utf-8-sig'))['marcas']
if isinstance(marcas, dict): marcas = [marcas]
quadros = {}
with av.open(gravacao) as c:
    v = c.streams.video[0]
    alvo = sorted((m['t'] - 0.5, m['nome']) for m in marcas)   # a marca e batida 2,5 s depois do toque: meio segundo antes dela a imagem ja esta parada
    k = 0
    for q in c.decode(v):
        if k >= len(alvo): break
        t = float(q.pts * v.time_base)
        if t >= alvo[k][0]:
            quadros[alvo[k][1]] = (t, q.to_ndarray(format='rgb24'))
            k += 1
diz(f'  gravacao: {len(quadros)} de {len(marcas)} quadros achados')
medidas = {}
for m in marcas:
    nome = m['nome']
    if nome not in quadros:
        confere(f'{nome}: quadro existe na gravacao', False); continue
    t, img = quadros[nome]
    h, w = img.shape[:2]
    lado = borda(img[h // 2, :, :], w // 2)
    alto = borda(img[:, w // 2, :], h // 2)
    if not lado or not alto:
        confere(f'{nome}: o quadrado branco esta no meio do quadro', False, f'(t={t:.2f} s)'); continue
    medidas[nome] = (lado, alto, fundo(img), h)
    if base is None and nome == 'antes de tudo':
        base = (lado[1] - lado[0], alto[1] - alto[0])
        diz(f'LARGURA_BASE={base[0]:.2f} ALTURA_BASE={base[1]:.2f}')
if base is None:
    confere('medida de base (antes de tudo) existe', False); sys.exit(0)
ref = medidas.get('antes de tudo') or medidas.get('aberto de novo')
for m in marcas:
    nome = m['nome']
    if nome not in medidas: continue
    lado, alto, f, h = medidas[nome]
    larg, alt = lado[1] - lado[0], alto[1] - alto[0]
    texto = f'(largura {larg:.2f}, altura {alt:.2f}, fundo {f}; base {base[0]:.2f} x {base[1]:.2f})'
    if nome not in ESPERADO:
        diz(f'  so medido, {nome}: {texto}'); continue
    fracao, fundoEsperado = ESPERADO[nome]
    come = fracao * h
    ok = abs(larg - (base[0] - come)) <= 2.0 and abs(alt - (base[1] - come)) <= 2.0 and f == fundoEsperado
    confere(f'no ar, {nome}: o quadrado mede a base menos {come:.1f} pontos (limite 2) e o fundo e {fundoEsperado}', ok, texto)
    if fracao > 0 and ref:
        recuoEsq = lado[0] - ref[0][0]; recuoDir = ref[0][1] - lado[1]; recuoCima = alto[0] - ref[1][0]; recuoBaixo = ref[1][1] - alto[1]
        recuos = [recuoEsq, recuoDir, recuoCima, recuoBaixo]
        confere(f'no ar, {nome}: os quatro lados recuam igual (diferenca ate 1,5 ponto)', max(recuos) - min(recuos) <= 1.5,
                f'(esquerda {recuoEsq:.2f}, direita {recuoDir:.2f}, em cima {recuoCima:.2f}, embaixo {recuoBaixo:.2f})')
