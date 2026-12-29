# El icono: una consola plegable dibujada a mano, sin nada de ningún juego
from PIL import Image, ImageDraw
import subprocess, os, shutil
S=2048; i=Image.new('RGBA',(S,S)); d=ImageDraw.Draw(i)
def r(b,rad,c): d.rounded_rectangle([x*2 for x in b],rad*2,fill=c)
r((100,100,924,924),185,(28,36,58,255))
r((232,190,792,492),44,(238,242,250,255)); r((232,532,792,834),44,(238,242,250,255))
r((300,484,460,540),20,(255,176,58,255)); r((564,484,724,540),20,(255,176,58,255))
r((300,240,724,442),18,(74,144,226,255)); r((370,582,654,784),18,(58,190,160,255))
r((264,668,344,694),10,(28,36,58,255)); r((291,641,317,721),10,(28,36,58,255))
for x,y in ((720,650),(720,712),(689,681),(751,681)): d.ellipse([2*(x-14),2*(y-14),2*(x+14),2*(y+14)],fill=(28,36,58,255))
i=i.resize((1024,1024),Image.LANCZOS); os.makedirs('i.iconset',exist_ok=True)
for n in (16,32,128,256,512):
    i.resize((n,n),Image.LANCZOS).save(f'i.iconset/icon_{n}x{n}.png'); i.resize((2*n,2*n),Image.LANCZOS).save(f'i.iconset/icon_{n}x{n}@2x.png')
subprocess.run(['iconutil','-c','icns','i.iconset','-o','icono.icns'],check=True); shutil.rmtree('i.iconset'); i.save('icono.png')
