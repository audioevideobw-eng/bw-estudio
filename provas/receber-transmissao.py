# Receptor local de transmissao para as provas (so 127.0.0.1): espera UMA transmissao RTMP, guarda o som em .npy.
# Uso: python receber-transmissao.py <saida.npy> [porta]
import sys
import numpy as np
import av

saida = sys.argv[1]; porta = sys.argv[2] if len(sys.argv) > 2 else '1935'
SR = 48000
pedacos = []
try:
    with av.open(f'rtmp://127.0.0.1:{porta}/live/teste', options={'listen': '1', 'timeout': '120'}) as c:
        r = av.AudioResampler(format='fltp', layout='stereo', rate=SR)
        for quadro in c.decode(audio=0):
            for f in r.resample(quadro): pedacos.append(f.to_ndarray().mean(axis=0))
except Exception as e:
    print('receptor: fim com', type(e).__name__, e, flush=True)
x = np.concatenate(pedacos).astype(np.float32) if pedacos else np.zeros(0, dtype=np.float32)
np.save(saida, x)
print(f'receptor: {len(x) / SR:.1f} s de som recebidos', flush=True)
