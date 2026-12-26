# Conta, em duas fotos da tela, os pontos na cor ambar do aviso "Faltam" (3.6): antes do aviso e com o aviso.
# Uso: python contar-cor.py <foto-normal.png> <foto-ambar.png>
import sys
import numpy as np
import av

def pontos(caminho):
    with av.open(caminho) as c:
        img = next(c.decode(video=0)).to_ndarray(format='rgb24').astype(np.int16)
    r, g, b = img[..., 0], img[..., 1], img[..., 2]
    # ambar do aviso: 255, 181, 71 (com folga para a suavizacao das letras)
    return int(((np.abs(r - 255) < 28) & (np.abs(g - 181) < 28) & (np.abs(b - 71) < 40)).sum())

try:
    antes, depois = pontos(sys.argv[1]), pontos(sys.argv[2])
    ok = depois >= antes + 40
    print(('[PASSOU] ' if ok else '[FALHOU] ') + f'o Faltam fica ambar na tela nos ultimos 10 s (pontos na cor ambar na foto: {antes} antes, {depois} com o aviso)', flush=True)
except Exception as e:
    print(f'[FALHOU] medir a cor ambar nas fotos ({e})', flush=True)
