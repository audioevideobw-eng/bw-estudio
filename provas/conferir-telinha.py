# Confere, numa foto da tela, a telinha "Como vai ficar" da janela do PIP (3.7): com o PIP ainda FORA do ar,
# ela tem de mostrar o programa com a fonte pequena por cima, no canto e no tamanho escolhidos.
# Uso: python conferir-telinha.py <foto.png> <cenas-de-exemplo.json> <x,y,largura,altura da telinha na tela>
import json, sys
import numpy as np
import av

def diz(t): print(t, flush=True)
try:
    foto, cenas, ret = sys.argv[1], sys.argv[2], sys.argv[3]
    X, Y, W, H = [float(v) for v in ret.replace(';', ',').split(',')]
    ev = json.load(open(cenas, encoding='utf-8-sig'))
    cores = {s['name']: s['settings']['color'] for s in ev['sources'] if s['id'] == 'color_source'}
    cena = {}
    for s in ev['sources']:
        if s['id'] == 'scene':
            n = cores[s['settings']['items'][0]['name']]; cena[s['name']] = (n & 255, (n >> 8) & 255, (n >> 16) & 255)
    with av.open(foto) as c:
        img = next(c.decode(video=0)).to_ndarray(format='rgb24').astype(np.int16)
    # a imagem cabe inteira na telinha, centralizada (16 por 9)
    e = min(W / 1280.0, H / 720.0); w, h = 1280 * e, 720 * e; x0, y0 = X + (W - w) / 2, Y + (H - h) / 2
    def cor(fx, fy):
        px, py = int(x0 + fx * w), int(y0 + fy * h)
        return img[py - 2:py + 3, px - 2:px + 3].reshape(-1, 3).mean(axis=0)
    def perto(a, b): return max(abs(float(p) - float(q)) for p, q in zip(a, b)) <= 14
    # PIP salvo: em cima, a esquerda, Grande (40% da tela, margem de 3% da largura)
    mg = 0.03; cx = mg + 0.20; cy = (1280 * mg) / 720 + 0.20
    meio, quadrinho, fora = cor(0.75, 0.75), cor(cx, cy), cor(mg + 0.40 + 0.03, cy)
    ok = perto(meio, cena['Palco aberto']) and perto(quadrinho, cena['Slides']) and perto(fora, cena['Palco aberto'])
    diz(('[PASSOU] ' if ok else '[FALHOU] ') + 'a telinha Como vai ficar mostra, com o PIP FORA do ar, o programa com a fonte pequena no lugar escolhido '
        + f"(telinha de {W:.0f}x{H:.0f} pontos; programa {tuple(int(v) for v in meio)}, dentro do quadrinho {tuple(int(v) for v in quadrinho)}, logo ao lado {tuple(int(v) for v in fora)})")
except Exception as ex:
    diz(f'[FALHOU] conferir a telinha Como vai ficar ({ex})')
