# Abre o arquivo gravado inteiro e conta o que tem dentro.
import sys, av
c = av.open(sys.argv[1]); v = c.streams.video[0]; a = list(c.streams.audio)
ini = fim = None; n = erros = 0; som = [0] * len(a)
for p in c.demux():
    try:
        for q in p.decode():
            if p.stream.type == 'video':
                n += 1; t = float(q.pts * q.time_base); ini = t if ini is None else ini; fim = t
            else:
                som[a.index(p.stream)] += q.samples
    except Exception:
        erros += 1
print(f"{v.codec_context.name} {v.width}x{v.height} fps={float(v.average_rate):.2f} quadros={n} segundos={(fim or 0) - (ini or 0):.2f} erros={erros} trilhas={len(a)} "
      + ' '.join(f"{x.codec_context.name} {x.rate} {s / x.rate:.1f}s" for x, s in zip(a, som)))
