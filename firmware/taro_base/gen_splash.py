# Pre-render Cyrillic splash text (1-bit, MSB-left, 1 = ink) into splash_text.h for LovyanGFX drawBitmap.
from PIL import Image, ImageDraw, ImageFont
D='/usr/share/fonts/truetype/dejavu/'
def bmp(name, text, font, size):
    f=ImageFont.truetype(D+font,size); x0,y0,x1,y1=f.getbbox(text)
    w=((x1-x0)+7)//8*8; h=y1-y0
    im=Image.new('L',(w,h),0); ImageDraw.Draw(im).text((-x0,-y0),text,font=f,fill=255)
    im=im.point(lambda v:255 if v>110 else 0).convert('1')
    data=im.tobytes()
    return f'const uint16_t {name}_W={w}, {name}_H={h};\nconst uint8_t {name}[] PROGMEM={{{",".join(map(str,data))}}};\n'
with open('splash_text.h','w') as o:
    o.write('#pragma once\n')
    o.write(bmp('TITLE','ТАРО-ПК','DejaVuSerif-Bold.ttf',110))
    o.write(bmp('SUB','гадальный компьютер · 1986','DejaVuSans.ttf',30))
    o.write(bmp('WAIT','загрузка колоды…','DejaVuSans.ttf',26))
    o.write(bmp('K0','одна карта','DejaVuSans-Bold.ttf',26))
    o.write(bmp('K1','три карты','DejaVuSans-Bold.ttf',26))
    o.write(bmp('K2','да / нет','DejaVuSans-Bold.ttf',26))
print(open('splash_text.h').read()[:120])
