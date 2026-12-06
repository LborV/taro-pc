"""Render a Taro-PC ticket (384 px, 1-bit) and optionally print it over USB.
usage: python3 ticket.py [--print]"""
import sys, time, datetime
from PIL import Image, ImageDraw, ImageFont, ImageOps, ImageEnhance
W = 384
D = '/usr/share/fonts/truetype/dejavu/'
def f(name, sz): return ImageFont.truetype(D + name, sz)

def card_img(path, width=300):
    im = Image.open(path).convert('L')
    im = im.resize((width, round(im.height * width / im.width)), Image.LANCZOS)
    im = ImageOps.autocontrast(im, cutoff=1)
    im = ImageEnhance.Brightness(im).enhance(1.12)   # thermal prints dark; lift mids
    return im.convert('1', dither=Image.FLOYDSTEINBERG)

def wrap(d, text, font, maxw):
    out, line = [], ''
    for word in text.split():
        t = (line + ' ' + word).strip()
        if d.textlength(t, font=font) <= maxw: line = t
        else: out.append(line); line = word
    if line: out.append(line)
    return out

def ticket(card_path, number, name, position, meaning, advice):
    img = Image.new('L', (W, 1400), 255); d = ImageDraw.Draw(img); y = 0
    def center(txt, font, dy):
        nonlocal y
        d.text(((W - d.textlength(txt, font=font)) // 2, y), txt, font=font, fill=0); y += dy
    center('· ТАРО-ПК ·', f('DejaVuSerif-Bold.ttf', 30), 38)
    center(datetime.date.today().strftime('%d.%m.%Y'), f('DejaVuSans-Bold.ttf', 18), 28)
    c = card_img(card_path).convert('L'); img.paste(c, ((W - c.width) // 2, y)); y += c.height + 10
    center(f'{number} · {name}', f('DejaVuSerif-Bold.ttf', 30), 38)
    center(position, f('DejaVuSans-Bold.ttf', 20), 32)
    body = f('DejaVuSans-Bold.ttf', 22)
    for line in wrap(d, meaning, body, W - 16):
        d.text((8, y), line, font=body, fill=0); y += 29
    y += 8; d.line((40, y, W - 40, y), fill=0, width=2); y += 12
    small = f('DejaVuSans-Bold.ttf', 24)
    for line in wrap(d, 'Совет дня: ' + advice, small, W - 16):
        d.text((8, y), line, font=small, fill=0); y += 31
    img = img.crop((0, 0, W, y + 6))
    return img.point(lambda v: 0 if v < 170 else 255).convert('1')  # AA text -> threshold (slightly fatter strokes)

def print_usb(img):
    from prn import P, rows
    p = P(); p.w([27, 64]); time.sleep(0.1)
    p.w([27, 55, 7, 140, 40])            # heat: 1.4 ms, 400 us interval (default 80/2 is too pale)
    R = rows(img); wb = len(R[0]); H = len(R)
    # one GS v 0 for the whole image (24-row bands split letters at seams), rows paced 15 ms (verified best)
    p.w([29, 118, 0x30, 0, wb, 0, H & 255, H >> 8])
    for r in R:                          # trickle rows: the printer drops data if flooded
        p.w(r); time.sleep(0.015)
    p.w([27, 100, 4])   # feed 4 lines
    time.sleep(0.5)

if __name__ == '__main__':
    img = ticket('../assets/cards/00_fool.jpg', '0', 'ШУТ', 'прямое положение',
                 'Начало пути, лёгкость и доверие к миру. Время шагнуть в неизвестное без лишних раздумий.',
                 'скажи «да» тому, что давно откладываешь.')
    img.save('../out/ticket_preview.png'); print(img.size)
    if '--print' in sys.argv: print_usb(img); print('printed')
