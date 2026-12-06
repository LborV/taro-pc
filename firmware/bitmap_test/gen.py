# Render a Cyrillic test receipt (384 px wide) into bitmap.h for the CSN-A2 (GS v 0, MSB-left).
from PIL import Image, ImageDraw, ImageFont
W=384
F='/usr/share/fonts/truetype/dejavu/'
blocks=[("DejaVuSerif-Bold.ttf",44,"Таро-ПК","c"),
        ("DejaVuSans.ttf",30,"Привет, Яна! ёЁ","c"),
        ("DejaVuSans.ttf",22,"Шут — начало пути,\nсвобода и доверие\nк миру.","l"),
        ("DejaVuSerif.ttf",18,"Съешь же ещё этих мягких\nфранцузских булок, да выпей чаю.","l")]
img=Image.new('1',(W,2000),1); d=ImageDraw.Draw(img); y=4
for f,sz,txt,al in blocks:
    font=ImageFont.truetype(F+f,sz)
    for line in txt.split("\n"):
        w=d.textlength(line,font=font); x=(W-w)//2 if al=="c" else 6
        d.text((x,y),line,font=font,fill=0); y+=int(sz*1.3)
    y+=10
d.line((20,y,W-20,y),fill=0,width=2); y+=8
img=img.crop((0,0,W,y)); img.save('preview.png')
data=bytes(255-b for b in img.tobytes())   # PIL '1': 1=white; printer: 1=black
with open('bitmap.h','w') as o:
    o.write(f"#pragma once\nconst uint16_t BMP_W_BYTES={W//8}, BMP_H={y};\nconst uint8_t BMP[] PROGMEM={{"+",".join(map(str,data))+"};\n")
print(y,len(data))
