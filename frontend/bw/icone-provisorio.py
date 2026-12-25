# Ícone PROVISÓRIO do BW Estúdio (25/12/2026). Cores do desenho aprovado (entregas/2.1). Falta o "sim" do dono para o desenho do ícone.
from PIL import Image, ImageDraw, ImageFont
S=4; N=256*S
FUNDO=(6,8,13,255); PAINEL=(17,20,27,255); AMBAR=(255,181,71,255); VERM=(196,38,46,255); TEXTO=(245,241,234,255)
def base(com_texto=True, selo=None):
    im=Image.new('RGBA',(N,N),(0,0,0,0)); d=ImageDraw.Draw(im)
    d.rounded_rectangle((8*S,8*S,248*S,248*S),radius=56*S,fill=FUNDO,outline=(48,54,66,255),width=3*S)
    if com_texto: x0,y0,x1,y1=52,50,204,146; w=13
    else: x0,y0,x1,y1=40,62,216,178; w=18
    d.rounded_rectangle((x0*S,y0*S,x1*S,y1*S),radius=18*S,fill=PAINEL,outline=AMBAR,width=w*S)
    # triângulo "no ar" dentro da tela
    cx=(x0+x1)/2; cy=(y0+y1)/2; t=(y1-y0)*0.22
    d.polygon([((cx-t*0.8)*S,(cy-t)*S),((cx-t*0.8)*S,(cy+t)*S),((cx+t)*S,cy*S)],fill=AMBAR)
    r=20 if com_texto else 26
    d.ellipse(((x1-r+6)*S,(y0-r-2+8)*S,(x1+r+6)*S,(y0+r-2+8)*S),fill=VERM,outline=FUNDO,width=5*S)
    if com_texto:
        f=ImageFont.truetype('Michroma.ttf',50*S); b=d.textbbox((0,0),'BW',font=f)
        d.text(((256*S-(b[2]-b[0]))/2-b[0],168*S-b[1]),'BW',font=f,fill=TEXTO)
    if selo=='pausa':
        d.ellipse((150*S,150*S,250*S,250*S),fill=AMBAR,outline=FUNDO,width=6*S)
        d.rounded_rectangle((180*S,176*S,194*S,224*S),radius=4*S,fill=FUNDO); d.rounded_rectangle((206*S,176*S,220*S,224*S),radius=4*S,fill=FUNDO)
    if selo=='ativo':
        d.ellipse((150*S,150*S,250*S,250*S),fill=VERM,outline=TEXTO,width=8*S)
    return im
def red(im,n): return im.resize((n,n),Image.LANCZOS)
cheio=base(True); simples=base(False)
red(cheio,256).save('bw-estudio-256.png')
red(simples,256).save('obs.png'); red(base(False,'pausa'),256).save('obs_paused.png'); red(base(False,'ativo'),256).save('tray_active.png')
tam=[16,20,24,32,40,48,64,256]
quadros=[red(simples if n<48 else cheio,n) for n in tam]
quadros[-1].save('bw-estudio.ico',format='ICO',append_images=quadros[:-1],sizes=[(n,n) for n in tam])
f=Image.new('RGBA',(1000,290),(60,64,72,255))
for k,(i,n) in enumerate([(cheio,256),(simples,256),(base(False,'pausa'),128),(base(False,'ativo'),128)]): f.alpha_composite(red(i,n),(10+ (266*k if k<3 else 266*2+138),10))
for k,n in enumerate([16,24,32,48]): f.alpha_composite(red(simples if n<48 else cheio,n),(820+k*0+ sum([16,24,32,48][:k])+k*8,200))
f.save('folha.png')
