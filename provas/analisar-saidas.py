# Confere o que saiu para cada "aparelho de bancada" (arquivo) contra a trilha da mesma mistura na gravacao (3.9b-2).
# Uso: python analisar-saidas.py <gravacao.mkv> <sala.f32> <fone.f32>
# Tom A (440 Hz) so na Sala; Tom B (1000 Hz) so no Fone; Tom C (2500 Hz) na Sala e no Telao.
import sys
import numpy as np
import av

SR = 48000
TONS = {'Tom A': 440.0, 'Tom B': 1000.0, 'Tom C': 2500.0}
TEM, NAO_TEM = -20.0, -60.0

def diz(t): print(t, flush=True)
def confere(nome, ok, detalhe=''): diz(('[PASSOU] ' if ok else '[FALHOU] ') + nome + (' ' + detalhe if detalhe else ''))

def trilhas_de(caminho):
    with av.open(caminho) as c: n = len(c.streams.audio)
    saida = []
    for i in range(n):
        p = []
        with av.open(caminho) as c:
            r = av.AudioResampler(format='fltp', layout='stereo', rate=SR)
            for q in c.decode(audio=i):
                for f in r.resample(q): p.append(f.to_ndarray().mean(axis=0))
        saida.append(np.concatenate(p).astype(np.float64) if p else np.zeros(0))
    return saida

def niveis(x, f):
    # a saida grava desde que o programa abre; as rotas so sao postas depois. Vale o trecho em que a gravacao
    # estava rodando: de 27 s a 9 s antes do fim do arquivo (o roteiro grava 30 s e fecha 5 a 7 s depois).
    x = x[-27 * SR:-9 * SR]
    a, b = 0, len(x)
    n = []
    for i in range(a, b - SR, SR // 2):
        seg = x[i:i + SR]; t = np.arange(i, i + SR) / SR
        amp = 2.0 * abs(np.mean(seg * np.hanning(SR) * np.exp(-2j * np.pi * f * t))) / 0.5
        n.append(20.0 * np.log10(max(amp, 1e-10)))
    return (min(n), max(n), len(n)) if n else (None, None, 0)

def do_arquivo(caminho):
    bruto = np.fromfile(caminho, dtype='<f4')
    return bruto[:len(bruto) // 2 * 2].reshape(-1, 2).mean(axis=1).astype(np.float64)

gravacao, arq_sala, arq_fone = sys.argv[1:4]
modo_sala = sys.argv[4] if len(sys.argv) > 4 else 'igual'
modo_fone = sys.argv[5] if len(sys.argv) > 5 else 'igual'
tg = trilhas_de(gravacao)
sala, fone = do_arquivo(arq_sala), do_arquivo(arq_fone)
diz(f'  gravacao: {len(tg)} trilhas, {len(tg[0]) / SR if tg else 0:.1f} s; saida da Sala: {len(sala) / SR:.1f} s; saida do Fone: {len(fone) / SR:.1f} s')
ok_tam = len(tg) == 6 and len(sala) > 15 * SR and len(fone) > 15 * SR
confere('as duas saidas de bancada receberam som por mais de 15 s e a gravacao tem as 6 trilhas', ok_tam)
if not ok_tam: sys.exit(0)

esperado = {'Sala': (sala, {'Tom A': True, 'Tom B': False, 'Tom C': True}), 'Fone': (fone, {'Tom A': False, 'Tom B': True, 'Tom C': False})}
for nome, (x, quem) in esperado.items():
    for tom, deve in quem.items():
        pior, melhor, n = niveis(x, TONS[tom])
        if deve: confere(f'saida {nome}: {tom} ESTA', n >= 20 and pior >= TEM, f'(de {pior:.1f} a {melhor:.1f} dB em {n} janelas)')
        else: confere(f'saida {nome}: {tom} NAO esta (abaixo de {NAO_TEM:.0f} dB)', n >= 20 and melhor <= NAO_TEM, f'(o mais alto: {melhor:.1f} dB em {n} janelas)')

# a saida e a MESMA mistura da trilha: alinha um trecho do meio e compara amostra por amostra
def compara(nome, x, trilha):
    n = 8 * SR
    a = x[-22 * SR:-14 * SR]   # 8 s de dentro do tempo de gravacao
    if len(a) < n or len(trilha) < n + 2 * SR:
        confere(f'saida {nome} igual a trilha da mesma mistura', False, '(trecho curto demais)'); return
    # procura o trecho na trilha (a saida comeca em outra hora): correlacao por FFT num pedaco de 1 s
    ped = a[:SR]
    m = 1 << int(np.ceil(np.log2(len(trilha) + SR)))
    c = np.fft.irfft(np.fft.rfft(trilha, m) * np.conj(np.fft.rfft(ped, m)), m)[:len(trilha) - n]
    pos = int(np.argmax(c))
    b = trilha[pos:pos + n]
    if len(b) < n:
        confere(f'saida {nome} igual a trilha da mesma mistura', False, '(nao achei o trecho)'); return
    dif = a - b
    rms = 20.0 * np.log10(max(float(np.sqrt(np.mean(dif ** 2))), 1e-10))
    pico = 20.0 * np.log10(max(float(np.max(np.abs(dif))), 1e-10))
    confere(f'saida {nome}: 8 s seguidos iguais a trilha da mesma mistura, sem amostra faltando nem sobrando', pico <= -80.0, f'(diferenca: media {rms:.1f} dB, pico {pico:.1f} dB)')

def continuo(nome, x):
    """saida reamostrada (o seguidor entrou): nao da para comparar amostra por amostra; confere que nao ha buraco nem estalo"""
    y = x[-27 * SR:-9 * SR]
    quieto = (np.abs(y) < 0.005).astype(np.int32)
    buracos = int(np.count_nonzero(np.convolve(quieto, np.ones(24, dtype=np.int32), 'valid') == 24))
    d = np.abs(np.diff(y)); n = len(d) // 4800
    por_janela = d[:n * 4800].reshape(n, 4800).max(axis=1)
    pior = float(por_janela.max()) / float(np.median(por_janela))
    confere(f'saida {nome} (relogio seguido): 18 s sem buraco de silencio e sem salto maior que 1,10x o do proprio som', buracos == 0 and pior <= 1.10, f'({buracos} trechos mudos; pior salto {pior:.3f}x em {n} janelas)')

# Criterio do lider (26/12 16h35): com o som tirado direto de cada fonte, a saida com MAIS de uma fonte nao e mais identica
# a trilha da mistura (cada fonte tem a sua fila). Vale: cada fonte identica, amostra por amostra; e a diferenca entre
# duas fontes de ate 1 ms, medida no comeco e no fim da gravacao, sem crescer.
def por_fonte(nome, x, partes):
    n = 8 * SR
    dur = len(tg[0])
    janelas = (('comeco', x[-dur + 2 * SR:-dur + 10 * SR]), ('fim', x[-22 * SR:-14 * SR]))
    total = sum(p for _, p in partes)
    rel = {}
    for qual, a in janelas:
        if len(a) < n or len(total) < n + 2 * SR:
            confere(f'saida {nome} ({qual}): trecho para comparar', False, '(curto demais)'); return
        m = 1 << int(np.ceil(np.log2(len(total) + SR)))
        c = np.fft.irfft(np.fft.rfft(total, m) * np.conj(np.fft.rfft(a[:SR], m)), m)[:len(total) - n - 2400]
        pos = max(int(np.argmax(c)), 1200)
        def procura(pos):
            desl = []
            for rot, parte in partes:
                melhor, onde = None, 0
                for d in range(-480, 481):   # ate 10 ms para cada lado
                    v = float(np.dot(a, parte[pos + d:pos + d + n]))
                    if melhor is None or v > melhor + 1e-9 or (abs(v - melhor) <= 1e-9 and abs(d) < abs(onde)): melhor, onde = v, d
                desl.append(onde)
            return desl
        # a primeira procura acha o lugar pelo tom (que se repete) e pode cair centenas de amostras ao lado: recentra pelo
        # que a primeira fonte achou e procura de novo, ate duas vezes
        desl = procura(pos)
        for _ in range(2):
            if max(abs(d) for d in desl) < 400: break
            pos = max(pos + desl[0], 1200); desl = procura(pos)
        resto = a.copy()
        for (rot, parte), onde in zip(partes, desl): resto = resto - parte[pos + onde:pos + onde + n]
        pico = 20.0 * np.log10(max(float(np.max(np.abs(resto))), 1e-10))
        rms = 20.0 * np.log10(max(float(np.sqrt(np.mean(resto ** 2))), 1e-10))
        rel[qual] = (max(desl) - min(desl))
        detalhe = f'(sobra: media {rms:.1f} dB, pico {pico:.1f} dB; ' + ', '.join(f'{r} {d:+d} amostras' for (r, _), d in zip(partes, desl)) + ')'
        if len(partes) > 1:
            # Lider, 27/12 05h07: com DUAS fontes na mesma saida, "identica a trilha" deixa de ser criterio. Cada fonte tem a
            # fila dela e pode ficar 1 amostra (0,021 ms) fora da outra; ninguem ouve, e alinhar na amostra e mexer no miolo
            # das saidas. O criterio dessa saida e a linha de baixo: ate 1 ms entre as fontes, igual no comeco e no fim.
            # "Identica a trilha" continua valendo para a saida com UMA fonte (o Fone).
            diz(f'  MEDIDO, NAO E CRITERIO (lider, 27/12 05h07; saida com duas fontes): saida {nome} ({qual}) contra a trilha {detalhe}')
        else:
            confere(f'saida {nome} ({qual}): cada fonte identica a da trilha, sem amostra faltando nem sobrando', pico <= -80.0, detalhe)
    if len(partes) > 1:
        # Lider, 27/12 08h43 (resposta 10): esta conta compara a NOSSA fila (chegada mais cedo) com a mistura do programa
        # (chegada do primeiro bloco). Sao duas contas do mesmo relogio, e a diferenca entre elas (0 a 11 ms, muda a cada
        # abertura) nao diz qual esta certa. A regua das duas fontes agora e propria: provar-3.9b-2r (o MESMO som em duas
        # fontes, medido um contra o outro no arquivo da saida; ate 15 ms). Aqui fica so o que nao depende da mistura:
        # a diferenca tem de ficar PARADA do comeco ao fim. O tamanho dela e escrito, sem ser criterio.
        diz(f"  MEDIDO, NAO E CRITERIO (lider, 27/12 08h43): saida {nome}: diferenca entre as duas fontes, contra a mistura do programa: {rel['comeco'] / 48.0:.3f} ms")
        confere(f'saida {nome}: a diferenca entre as duas fontes fica parada do comeco ao fim de {dur / SR / 60:.1f} minutos (ate 1 amostra)',
                abs(rel['fim'] - rel['comeco']) <= 1,
                f"(comeco: {rel['comeco']} amostras = {rel['comeco'] / 48.0:.3f} ms; fim: {rel['fim']} amostras = {rel['fim'] / 48.0:.3f} ms)")

if modo_sala == 'igual': por_fonte('Sala', sala, (('Tom A', tg[3] - tg[5]), ('Tom C', tg[5])))
else: continuo('Sala', sala)
if modo_fone == 'igual': por_fonte('Fone', fone, (('Tom B', tg[4]),))
else: continuo('Fone', fone)
