# Le da GRAVACAO a sequencia do que foi para o ar na prova da lista de videos (3.6).
# Uso: python analisar-videos.py <gravacao.mkv> <marcas.json>
import json, sys
import numpy as np
import av

def diz(t): print(t, flush=True)
def confere(nome, ok, detalhe=''): diz(('[PASSOU] ' if ok else '[FALHOU] ') + nome + (' ' + detalhe if detalhe else ''))

def cor_de(rgb):
    r, g, b = [float(v) for v in rgb]
    if r > 190 and g > 190 and b > 190: return 'branco'
    if r < 45 and g < 45 and b < 45: return 'preto'
    if r > 140 and g < 100 and b < 100: return 'vermelho'
    if b > 140 and r < 100 and g < 100: return 'azul'
    return 'outra'

gravacao, arq = sys.argv[1], sys.argv[2]
m = json.load(open(arq, encoding='utf-8-sig'))
de, ate = m['corte'], m['fim']
trechos = []   # [cor, inicio, fim]
with av.open(gravacao) as c:
    v = c.streams.video[0]
    for q in c.decode(v):
        t = float(q.pts * v.time_base)
        if t < de - 0.5: continue
        if t > ate: break
        img = q.to_ndarray(format='rgb24'); h, w = img.shape[:2]
        cor = cor_de(img[h // 2 - 4:h // 2 + 4, w // 2 - 4:w // 2 + 4].reshape(-1, 3).mean(axis=0))
        if trechos and trechos[-1][0] == cor: trechos[-1][2] = t
        else: trechos.append([cor, t, t])
grandes = [x for x in trechos if x[2] - x[1] >= 0.2]
diz('  o que foi para o ar depois do corte para Videos: ' + ' -> '.join(f"{c} {f - i:.1f} s" for c, i, f in grandes))
videos = [x for x in grandes if x[0] in ('vermelho', 'azul', 'branco')]
ordem = [x[0] for x in videos[:3]]
confere('cortar para Videos toca os tres videos em sequencia, na ordem da lista', ordem == ['vermelho', 'azul', 'branco'], f'({ordem})')
if ordem == ['vermelho', 'azul', 'branco']:
    dur = [x[2] - x[1] for x in videos[:3]]
    confere('cada video toca inteiro (6 s, com folga de meio segundo)', all(5.5 <= d <= 6.5 for d in dur), '(' + ', '.join(f'{d:.2f} s' for d in dur) + ')')
    espera = videos[0][1] - de
    diz(f'  do corte ate a primeira imagem do video: {espera * 1000:.0f} ms')
    trocas = [videos[1][1] - videos[0][2], videos[2][1] - videos[1][2]]
    diz('  intervalo sem imagem entre um video e o seguinte: ' + ' e '.join(f'{t * 1000:.0f} ms' for t in trocas))
    confere('a troca de um video para o seguinte leva menos de 1 s', all(t < 1.0 for t in trocas), '(' + ', '.join(f'{t * 1000:.0f} ms' for t in trocas) + ')')
    depois = [x for x in grandes if x[1] > videos[2][2]]
    confere('sem repetir, depois do ultimo video a lista para (tela preta, nada volta a tocar sozinho)', all(x[0] == 'preto' for x in depois) and len(depois) >= 1, f"({[x[0] for x in depois]})")
