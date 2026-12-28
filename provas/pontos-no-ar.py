# Cor de alguns pontos do ultimo quadro de uma gravacao: pontos-no-ar.py arquivo.mkv "x,y x,y" (em %)
# pontos-no-ar.py marcar cenas.json: duas cenas do exemplo contam como fonte adicionada pela mesa
import sys, json
if sys.argv[1] == 'marcar':
    d = json.load(open(sys.argv[2], encoding='utf-8'))
    for s in d['sources']:
        if s['id'] == 'scene' and s['name'] in ('Palco aberto', 'Plateia'):
            s.setdefault('private_settings', {})['bw_fonte_tipo'] = 'imagem'
    json.dump(d, open(sys.argv[2], 'w', encoding='utf-8'), ensure_ascii=False)
    sys.exit()
import av
ultimo = None
with av.open(sys.argv[1]) as c:
    for q in c.decode(video=0):
        ultimo = q
im = ultimo.to_ndarray(format='rgb24')
a, l = im.shape[:2]
saida = []
for p in sys.argv[2].split():
    x, y = (float(v) for v in p.split(','))
    px, py = min(l - 2, max(1, int(l * x / 100))), min(a - 2, max(1, int(a * y / 100)))
    saida.append(','.join(str(int(v)) for v in im[py - 1:py + 2, px - 1:px + 2].reshape(-1, 3).mean(0)))
print(' '.join(saida))
