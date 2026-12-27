# Prova da tela Som e rotas (3.14 no desenho): le o SOM que saiu, dos arquivos de bancada das saidas e da gravacao.
# Uso: python analisar-somrotas.py niveis <fone.f32> <esperados separados por virgula>
#      python analisar-somrotas.py exemplo <gravacao> <fone.f32> <telao.f32>
# Arquivo de bancada: float de 32 bits, 2 canais intercalados, 48.000 por segundo.
import sys
import numpy as np

def diz(t): print(t, flush=True)
def confere(nome, ok, detalhe=''): diz(('[PASSOU] ' if ok else '[FALHOU] ') + nome + (' ' + detalhe if detalhe else ''))

def blocos(caminho):
    """valor eficaz de cada decimo de segundo (os dois lados juntos)"""
    x = np.fromfile(caminho, dtype='<f4')
    x = x[:len(x) // 2 * 2].reshape(-1, 2)
    n = len(x) // 4800
    if n == 0: return np.zeros(0)
    return np.sqrt((x[:n * 4800].astype(np.float64) ** 2).reshape(n, 4800 * 2).mean(axis=1))

def patamares(r, minimo=15):
    """trechos de pelo menos 1,5 s em que o nivel ficou parado (4% de folga), na ordem; silencio = abaixo de 0,0003"""
    saida = []; i = 0
    while i < len(r):
        base = r[i]; j = i + 1
        while j < len(r) and ((base < 3e-4 and r[j] < 3e-4) or (base >= 3e-4 and abs(r[j] - base) <= 0.04 * base)): j += 1
        if j - i >= minimo:
            nivel = float(np.median(r[i:j]))
            nivel = 0.0 if nivel < 3e-4 else nivel
            if saida and ((saida[-1][0] == 0.0 and nivel == 0.0) or (saida[-1][0] > 0 and abs(nivel - saida[-1][0]) <= 0.04 * saida[-1][0])):
                saida[-1] = (saida[-1][0], saida[-1][1] + (j - i) / 10.0)
            else:
                saida.append((nivel, (j - i) / 10.0))
            i = j
        else:
            i += 1
    return saida

modo = sys.argv[1]
if modo == 'niveis':
    r = blocos(sys.argv[2]); esperados = [float(v) for v in sys.argv[3].split(',')]
    p = patamares(r)
    while p and p[0][0] == 0.0: p = p[1:]          # o silencio de antes de ligar a rota
    diz(f'  arquivo do Fone: {len(r) / 10:.1f} s; patamares achados (nivel eficaz, segundos): ' + ', '.join(f'{n:.4f} por {d:.1f} s' for n, d in p))
    base = p[0][0] if p else 0.0
    confere('com tudo em 100%, o tom chega ao Fone no nivel de origem (0,177 eficaz, 10% de folga)', 0.159 <= base <= 0.195, f'({base:.4f})')
    nomes = ['tudo em 100%', 'volume da SAIDA Fone em 50%', 'mais o volume da FONTE nessa saida em 50%', 'mais o volume da fonte em -12 dB', 'tudo de volta a 100%', 'fonte em Mudo', 'fonte Aberta de novo', 'rota desligada']
    if len(sys.argv) > 4: nomes = sys.argv[4].split('|')
    confere(f'a sequencia tem os {len(esperados)} patamares esperados, na ordem', len(p) == len(esperados), f'({len(p)} achados)')
    for k, esp in enumerate(esperados):
        if k >= len(p): break
        razao = p[k][0] / base if base else 0.0
        ok = (razao == 0.0) if esp == 0.0 else abs(razao - esp) <= 0.06 * esp
        confere(f'patamar {k + 1} ({nomes[k] if k < len(nomes) else "?"}): {esp:.4f} do nivel de origem, com 6% de folga', ok, f'(medido {razao:.4f})')
elif modo == 'exemplo':
    import av
    grav, fone, telao = sys.argv[2], sys.argv[3], sys.argv[4]
    partes = []
    with av.open(grav) as c:
        a = c.streams.audio[0]
        for q in c.decode(a): partes.append(q.to_ndarray().astype(np.float64).reshape(-1))
    x = np.concatenate(partes) if partes else np.zeros(1)
    if x.dtype != np.float64 or np.abs(x).max() > 2.0: x = x / 32768.0
    meio = x[len(x) // 5: len(x) * 4 // 5]
    eficazGrav = float(np.sqrt((meio ** 2).mean())) if len(meio) else 0.0
    rf = blocos(fone)[-30:]; rt = blocos(telao)[-30:]
    confere('o video que toca so no Telao NAO entra na gravacao (silencio no arquivo gravado)', eficazGrav < 1e-3, f'(nivel eficaz {eficazGrav:.6f})')
    confere('NAO entra no Fone (silencio nos ultimos 3 s do arquivo do Fone)', len(rf) == 30 and float(rf.max()) < 3e-4, f'(maior nivel {float(rf.max()) if len(rf) else -1:.6f})')
    confere('toca no Telao, no nivel de origem (0,177 eficaz, 10% de folga), parado nos ultimos 3 s', len(rt) == 30 and 0.159 <= float(np.median(rt)) <= 0.195 and float(rt.max() - rt.min()) <= 0.04 * float(np.median(rt)), f'(mediana {float(np.median(rt)) if len(rt) else -1:.4f})')
else:
    confere(f'modo conhecido ({modo})', False)
