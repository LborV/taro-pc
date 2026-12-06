"""Banded (24-row GS v chunks) vs single GS v command; bold 24 and bold 28; heat 140/40."""
import time
from PIL import Image, ImageDraw, ImageFont
from prn import P, rows
D='/usr/share/fonts/truetype/dejavu/'; W=384
def block(label):
    img=Image.new('L',(W,140),255); d=ImageDraw.Draw(img); y=0
    d.text((4,y),label,font=ImageFont.truetype(D+'DejaVuSans-Bold.ttf',18),fill=0); y+=26
    for sz in (24,28):
        d.text((4,y),'Начало пути, доверие',font=ImageFont.truetype(D+'DejaVuSans-Bold.ttf',sz),fill=0); y+=sz+10
    return img.crop((0,0,W,y+4)).point(lambda v: 0 if v<170 else 255).convert('1')
p=P(); p.w([27,64]); time.sleep(0.1); p.w([27,55,7,140,40])
R=rows(block('X: полосы по 24')); wb=len(R[0])
for y in range(0,len(R),24):
    b=R[y:y+24]; p.w([29,118,0x30,0,wb,0,len(b),0]+list(b''.join(b)))
p.w([27,100,1])
R=rows(block('Y: одной командой')); H=len(R)
p.w([29,118,0x30,0,wb,0,H&255,H>>8]+list(b''.join(R)))
p.w([27,55,7,80,2]); p.w([27,100,4]); time.sleep(0.5); print('sent')
