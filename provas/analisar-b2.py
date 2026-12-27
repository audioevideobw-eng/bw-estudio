# Prova B2: gera os videos e le a gravacao (cor e som em cada ponto; quadros pretos no meio)
import sys, os, fractions, numpy as np, av
CORES = {'um': (200, 40, 40), 'dois': (40, 160, 60), 'tres': (50, 70, 210), 'camera': (235, 190, 40)}
TONS = {'um': 500, 'dois': 1000, 'tres': 2000}
def gerar(pasta):
    for nome in ('um', 'dois', 'tres'):
        c = av.open(os.path.join(pasta, nome.capitalize() + '.mp4'), 'w')
        v = c.add_stream('libx264', rate=30); v.width, v.height, v.pix_fmt = 1280, 720, 'yuv420p'; v.options = {'g': '15', 'crf': '20'}
        s = c.add_stream('aac', rate=48000); s.layout = 'stereo'
        for i in range(600):
            q = np.zeros((720, 1280, 3), np.uint8); q[:] = CORES[nome]; x = i * 2; q[40:90, x:x + 50] = 255
            for p in v.encode(av.VideoFrame.from_ndarray(q, format='rgb24')): c.mux(p)
        for p in v.encode(): c.mux(p)
        n = 48000 * 20; som = (0.25 * np.sin(2 * np.pi * TONS[nome] * np.arange(n) / 48000)).astype(np.float32)
        for i in range(0, n - 1023, 1024):
            f = av.AudioFrame.from_ndarray(np.stack([som[i:i + 1024]] * 2), format='fltp', layout='stereo'); f.sample_rate = 48000; f.pts = i; f.time_base = fractions.Fraction(1, 48000)
            for p in s.encode(f): c.mux(p)
        for p in s.encode(): c.mux(p)
        c.close()
    q = np.zeros((1080, 1920, 3), np.uint8); q[:] = CORES['camera']
    c = av.open(os.path.join(pasta, 'camera.png'), 'w', format='image2', options={'update': '1'}); v = c.add_stream('png', rate=1); v.width, v.height, v.pix_fmt = 1920, 1080, 'rgb24'
    for p in v.encode(av.VideoFrame.from_ndarray(q, format='rgb24')): c.mux(p)
    for p in v.encode(): c.mux(p)
    c.close()
def cor(q):
    m = q[int(q.shape[0] * .5):int(q.shape[0] * .7), int(q.shape[1] * .3):int(q.shape[1] * .7)].reshape(-1, 3).mean(axis=0)
    if m.max() < 25: return 'preto'
    n, d = min(((k, np.abs(m - np.array(v)).max()) for k, v in CORES.items()), key=lambda t: t[1])
    return n if d < 45 else 'mistura'
def ler(grav, marcas):
    m = dict((p.split('=')[0], float(p.split('=')[1])) for p in marcas.split(',') if '=' in p)
    c = av.open(grav); vs, sa = c.streams.video[0], c.streams.audio[0]; vs.thread_type = 'AUTO'; cores = []; som = []; ini = None
    for pac in c.demux(vs, sa):
        for f in pac.decode():
            if isinstance(f, av.VideoFrame): cores.append((float(f.pts * f.time_base), cor(f.reformat(width=320, height=180, format='rgb24').to_ndarray())))
            else:
                if ini is None: ini = float(f.pts * f.time_base)
                a = f.to_ndarray(); a = a[0].reshape(-1, f.layout.nb_channels)[:, 0] if a.shape[0] == 1 else a[0]
                som.append(a.astype(np.float64) / (32768.0 if f.format.name.startswith('s16') else 2147483648.0 if f.format.name.startswith('s32') else 1.0))
    r = sa.rate; som = np.concatenate(som)
    for nome, t in m.items():
        perto = [k for x, k in cores if t - .1 <= x <= t + .4]; k = max(set(perto), key=perto.count) if perto else 'fora'
        i = int(max(0, t - (ini or 0)) * r); x = som[i:i + r // 2]; db = max(-120.0, 20 * np.log10(np.abs(x).max() + 1e-9)) if len(x) else 0
        print('%s cor=%s som=%.0f' % (nome, k, db if db > -70 else -120))
    print('PRETOS=%d de %d' % (sum(1 for x, k in cores if k == 'preto' and x > 1), len(cores)))
a = sys.argv
gerar(a[2]) if a[1] == 'gerar' else ler(a[2], a[3])
