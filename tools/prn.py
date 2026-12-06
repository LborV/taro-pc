"""Raw access to the CSN-A2 over USB (/dev/usb/lp0) for experiments."""
import os, select, time
from PIL import Image, ImageDraw, ImageFont
DEV = '/dev/usb/lp0'
FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'

class P:
    def __init__(s): s.fd = os.open(DEV, os.O_RDWR)
    def w(s, b): os.write(s.fd, bytes(b)); return s
    def t(s, txt): return s.w(txt.encode('ascii'))
    def r(s, timeout=0.5):
        out = b''; end = time.time() + timeout
        while time.time() < end:
            if select.select([s.fd], [], [], 0.05)[0]:
                try: out += os.read(s.fd, 64)
                except OSError: break
        return out

def render(text, size=28, width=384):
    font = ImageFont.truetype(FONT, size)
    img = Image.new('1', (width, int(size * 1.35)), 1)
    ImageDraw.Draw(img).text((4, 0), text, font=font, fill=0)
    return img

def rows(img):
    """MSB-left, 1=black, list of row byte strings."""
    w = img.width // 8
    data = bytes(255 - b for b in img.tobytes())
    return [data[i*w:(i+1)*w] for i in range(img.height)]
