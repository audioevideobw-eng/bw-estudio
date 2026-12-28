# Cor de alguns pontos do ultimo quadro de uma gravacao: pontos-no-ar.py arquivo.mkv "x,y x,y" (em %)
# pontos-no-ar.py marcar cenas.json: duas cenas do exemplo contam como fonte adicionada pela mesa
import sys, json
if sys.argv[1] == 'marcar':
    d = json.load(open(sys.argv[2], encoding='utf-8'))
    for s in d['sources']:
        if s['id'] == 'scene' and s['name'] in ('Palco aberto', 'Plateia'):
            s.setdefault('private_settings', {})['bw_fonte_tipo'] = 'imagem'
    # defeito 2 do teste do Marcos (28/12): um VIDEO parado, que fora do ar fica fechado e diz tamanho 0
    if len(sys.argv) > 3:
        import copy, av, numpy as np
        with av.open(sys.argv[3], 'w') as c:
            v = c.add_stream('libx264', rate=30); v.width, v.height, v.pix_fmt = 1280, 720, 'yuv420p'
            q = np.zeros((720, 1280, 3), np.uint8); q[:, :, 0] = 230; q[:, :, 1] = 40; q[:, :, 2] = 200
            for i in range(5400):
                for pac in v.encode(av.VideoFrame.from_ndarray(q, format='rgb24')): c.mux(pac)
            for pac in v.encode(): c.mux(pac)
        cor = next(s for s in d['sources'] if s['id'] == 'color_source')
        cena = copy.deepcopy(next(s for s in d['sources'] if s['id'] == 'scene' and s['name'] == 'Plateia'))
        midia = copy.deepcopy(cor)
        midia.update(id='ffmpeg_source', versioned_id='ffmpeg_source', name='Filme (entrada)',
                     settings={'is_local_file': True, 'local_file': sys.argv[3].replace('\\', '/'), 'close_when_inactive': True, 'restart_on_activate': True, 'looping': False})
        cena['name'] = 'Filme'; cena['private_settings'] = {'bw_fonte_tipo': 'ffmpeg_source', 'bw_fonte_entrada': 'Filme (entrada)', 'bw_mesa': True}
        it = cena['settings']['items'][0]; it['name'] = 'Filme (entrada)'; it['bounds_type'] = 2; it['bounds'] = {'x': 1280.0, 'y': 720.0}
        d['sources'] += [midia, cena]; d['scene_order'].append({'name': 'Filme'})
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
