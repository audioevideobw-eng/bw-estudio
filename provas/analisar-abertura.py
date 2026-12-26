# Le da GRAVACAO o que estava no ar logo depois de abrir o evento (2.9).
# Uso: python analisar-abertura.py <gravacao.mkv> <marcas.json> <cenas-de-exemplo.json>
# modo "fora": a lista de videos estava na previa; no ar tem de estar so o fundo, sem som.
# modo "pronta": a lista estava no ar; tem de estar parada no primeiro quadro (vermelho), sem som.
import json, sys
import numpy as np
import av

def diz(t): print(t, flush=True)
def confere(nome, ok, detalhe=''): diz(('[PASSOU] ' if ok else '[FALHOU] ') + nome + (' ' + detalhe if detalhe else ''))
gravacao, arq, cenas = sys.argv[1], sys.argv[2], sys.argv[3]
m = json.load(open(arq, encoding='utf-8-sig'))
ev = json.load(open(cenas, encoding='utf-8-sig'))
cores = {s['name']: s['settings']['color'] for s in ev['sources'] if s['id'] == 'color_source'}
cena = {}
for s in ev['sources']:
    if s['id'] == 'scene':
        n = cores[s['settings']['items'][0]['name']]; cena[s['name']] = (n & 255, (n >> 8) & 255, (n >> 16) & 255)
USADAS = {'Palco aberto': cena['Palco aberto'], 'Plateia': cena['Plateia'], 'Slides': cena['Slides'], 'vermelho': (255, 0, 0), 'azul': (0, 0, 255), 'preto': (0, 0, 0)}
def nome(rgb):
    d = lambda a: max(abs(float(p) - float(q)) for p, q in zip(rgb, a))
    k = min(USADAS, key=lambda k: d(USADAS[k]))
    return k if d(USADAS[k]) <= 45 else 'outra (%d,%d,%d)' % tuple(int(v) for v in rgb)
tr = []; n = 0
with av.open(gravacao) as c:
    v = c.streams.video[0]; fps = float(v.average_rate)
    for q in c.decode(v):
        img = q.to_ndarray(format='rgb24'); h, w = img.shape[:2]; n += 1
        cor = nome(img[h // 2 - 3:h // 2 + 3, w // 2 - 3:w // 2 + 3].reshape(-1, 3).mean(axis=0))
        if tr and tr[-1][0] == cor: tr[-1][1] += 1
        else: tr.append([cor, 1])
with av.open(gravacao) as c:
    r = av.AudioResampler(format='fltp', layout='mono', rate=48000); ped = []
    for q in c.decode(c.streams.audio[0]):
        for f in r.resample(q): ped.append(f.to_ndarray()[0])
x = np.concatenate(ped).astype(np.float64) if ped else np.zeros(1)
nivel = 20 * np.log10(max(float(np.sqrt(np.mean(x ** 2))), 1e-9))
diz(f'  {n} quadros a {fps:.0f} por segundo: ' + ' -> '.join(f'{c} {k} q' for c, k in tr) + f'; som da gravacao: {nivel:.1f} dB')
if m['modo'] == 'fora':
    confere('com Videos so na previa, no ar fica so a fonte certa em todos os quadros', n >= 200 and len(tr) == 1 and tr[0][0] == m['fundo'], f'({[c for c, k in tr]})')
    confere('e o som do video nao entra', nivel < -60.0, f'({nivel:.1f} dB)')
else:
    confere('com Videos no ar, a imagem fica parada no PRIMEIRO quadro do video (vermelho) em todos os quadros: o video nao anda', n >= 200 and len(tr) == 1 and tr[0][0] == 'vermelho', f'({[c for c, k in tr]}; o video troca de cor a cada segundo quando toca)')
    confere('e nao sai som do video', nivel < -60.0, f'({nivel:.1f} dB; tocando seria -15)')
