"""Single GS v 0 per block, rows trickled with a delay; compare heat and pacing."""
import time
from PIL import Image, ImageDraw, ImageFont
from prn import P, rows
D='/usr/share/fonts/truetype/dejavu/'; W=384
def block(label):
    img=Image.new('L',(W,150),255); d=ImageDraw.Draw(img); y=0
    d.text((4,y),label,font=ImageFont.truetype(D+'DejaVuSans-Bold.ttf',18),fill=0); y+=26
    for sz in (22,28):
        d.text((4,y),'Начало пути, доверие',font=ImageFont.truetype(D+'DejaVuSans-Bold.ttf',sz),fill=0); y+=sz+10
    return img.crop((0,0,W,y+4)).point(lambda v: 0 if v<170 else 255).convert('1')
def send(p,img,dt):
    R=rows(img); wb=len(R[0]); H=len(R)
    p.w([29,118,0x30,0,wb,0,H&255,H>>8])
    for r in R: p.w(r); time.sleep(dt)
p=P(); p.w([27,64]); time.sleep(0.1)
for label,heat,dt in [('A 80/2 8ms',(7,80,2),0.008),('B 140/40 8ms',(7,140,40),0.008),('C 140/40 15ms',(7,140,40),0.015),('D 120/10 12ms',(7,120,10),0.012)]:
    p.w([27,55,*heat]); time.sleep(0.05); send(p,block(label),dt); time.sleep(0.4); p.w([27,100,1]); time.sleep(0.2)
p.w([27,55,7,80,2]); p.w([27,100,4]); time.sleep(0.5); print('sent')
