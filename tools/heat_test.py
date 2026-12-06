"""Compare fonts x heat settings on one short strip (USB)."""
import time
from PIL import Image, ImageDraw, ImageFont
from prn import P, rows
D='/usr/share/fonts/truetype/dejavu/'; W=384
SAMPLE='Начало пути, лёгкость, доверие'
FONTS=[('1','DejaVuSans.ttf',20,False),('2','DejaVuSans-Bold.ttf',20,True),('3','DejaVuSans-Bold.ttf',24,True)]
def block(label):
    img=Image.new('L',(W,30*len(FONTS)+30),255); d=ImageDraw.Draw(img); y=0
    d.text((4,y),label,font=ImageFont.truetype(D+'DejaVuSans-Bold.ttf',18),fill=0); y+=26
    for tag,fn,sz,aa in FONTS:
        d.text((4,y),f'{tag} {SAMPLE}',font=ImageFont.truetype(D+fn,sz),fill=0); y+=sz+8
    img=img.crop((0,0,W,y+4))
    return img.point(lambda v: 0 if v<170 else 255).convert('1')   # AA then threshold -> slightly fatter strokes
def send(p,img):
    R=rows(img); wb=len(R[0])
    for y in range(0,len(R),24):
        b=R[y:y+24]; p.w([29,118,0x30,0,wb,0,len(b),0]+list(b''.join(b)))
HEATS=[('A: 80/2 (default)',7,80,2),('B: 140/40',7,140,40),('C: 200/80',7,200,80)]
p=P(); p.w([27,64]); time.sleep(0.1)
for label,n1,n2,n3 in HEATS:
    p.w([27,55,n1,n2,n3]); time.sleep(0.05)
    send(p,block(label)); p.w([27,100,1]); time.sleep(0.3)
p.w([27,55,7,80,2]); p.w([27,100,4]); time.sleep(0.5); print('sent')
