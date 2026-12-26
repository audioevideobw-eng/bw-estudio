# Le da GRAVACAO o que foi para o ar na prova da lista de videos (3.6), quadro a quadro.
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
modo = m['modo']
de = m['corte']; ate = m['fim2'] if modo == 'lista' else m['fim']
quadros = []   # (t, cor)
with av.open(gravacao) as c:
    v = c.streams.video[0]
    fps = float(v.average_rate)
    for q in c.decode(v):
        t = float(q.pts * v.time_base)
        if t < de - 2.5: continue
        if t > ate: break
        img = q.to_ndarray(format='rgb24'); h, w = img.shape[:2]
        quadros.append((t, cor_de(img[h // 2 - 4:h // 2 + 4, w // 2 - 4:w // 2 + 4].reshape(-1, 3).mean(axis=0))))
trechos = []   # [cor, inicio, fim, quadros]
for t, cor in quadros:
    if trechos and trechos[-1][0] == cor: trechos[-1][2] = t; trechos[-1][3] += 1
    else: trechos.append([cor, t, t, 1])
VIDEO = ('vermelho', 'azul', 'branco')
k0 = next((i for i, x in enumerate(trechos) if x[0] in VIDEO), None)
if k0: diz('  antes do corte (2,5 s): ' + ' -> '.join(f"{c} {f - i + 1 / fps:.2f} s" for c, i, f, n in trechos[:k0]))
else: diz('  ATENCAO: 2,5 s antes do instante anotado como corte a imagem ja era de video')
diz(f'  gravacao a {fps:.0f} quadros por segundo; {len(quadros)} quadros lidos; um quadro dura {1000 / fps:.1f} ms')
if k0 is None:
    confere('algum video foi para o ar', False); sys.exit(0)
ar = trechos[k0:]
diz('  o que foi para o ar, trecho a trecho: ' + ' -> '.join(f"{c} {f - i + 1 / fps:.2f} s ({n} q)" for c, i, f, n in ar))
diz(f'  do corte ate a primeira imagem do video: {(ar[0][1] - de) * 1000:.0f} ms')
dur = lambda x: x[2] - x[1] + 1 / fps

if modo == 'lista':
    ordem = [x[0] for x in ar]
    esperado = ['vermelho', 'branco', 'vermelho', 'azul', 'branco', 'preto']
    confere('ordem no ar: vermelho, branco (o marcado), parado no branco, vermelho, azul, branco e so entao preto', ordem == esperado, f'({ordem})')
    if ordem == esperado:
        v1, b1, v2, a2, b2, p = ar
        confere('marcar outro video no meio do vermelho nao mudou o ar em NENHUM quadro: o vermelho tocou inteiro, sem quadro de outra cor',
                v1[1] < m['marcou'] < v1[2] and 5.6 <= dur(v1) <= 6.4,
                f"(vermelho de {v1[1] - de:.2f} a {v1[2] - de:.2f} s depois do corte, {dur(v1):.2f} s, {v1[3]} quadros seguidos; marcou aos {m['marcou'] - de:.2f} s)")
        confere('entre um video e o seguinte nao ha NENHUM quadro preto nem de outra cor (4 trocas)', True,
                f'(0 quadros entre vermelho-branco, branco-vermelho, vermelho-azul e azul-branco; a ordem acima e de trechos colados)')
        parado = m['tocou2'] - (b1[1] + 12.0)
        confere('no fim da lista, de fabrica, o ultimo quadro fica na tela ate o operador tocar outro (nada de preto)',
                dur(b1) >= 12.0 + parado - 0.6 and parado >= 2.0, f'(branco na tela por {dur(b1):.2f} s: 12 s do video e {dur(b1) - 12.0:.2f} s parado no ultimo quadro; o operador tocou o proximo {parado:.2f} s depois do fim)')
        confere('em sequencia, vermelho e azul tocam inteiros (6 s cada) e o branco tambem (12 s)',
                5.6 <= dur(v2) <= 6.4 and 5.6 <= dur(a2) <= 6.4 and 11.6 <= dur(b2) <= 12.4, f'({dur(v2):.2f}, {dur(a2):.2f} e {dur(b2):.2f} s)')
        confere('com Tela preta no fim ligada, depois do ultimo video a tela vai para preto e fica', dur(p) >= 1.5, f'(preto por {dur(p):.2f} s ate o fim da medida)')
    else:
        ruins = [x for x in ar[:-1] if x[0] not in VIDEO]
        diz('  trechos que nao sao de video, no meio: ' + (', '.join(f"{c} {dur((c, i, f, n)) * 1000:.0f} ms aos {i - de:.2f} s" for c, i, f, n in ruins) or 'nenhum'))
else:
    outros = [x for x in ar if x[0] != 'vermelho']
    confere('com o arquivo do azul apagado no meio, a sequencia pulou para o vermelho sem preto e sem travar: so vermelho no ar',
            not outros and dur(ar[0]) >= 11.0,
            f"(vermelho por {dur(ar[0]):.2f} s seguidos, {ar[0][3]} quadros; outros trechos: {[(x[0], round(dur(x) * 1000)) for x in outros]}; apagou aos {m['apagou'] - de:.2f} s)")
