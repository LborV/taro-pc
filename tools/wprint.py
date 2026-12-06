"""Print on the Taro-PC printer through the panel over Wi-Fi (taro_base POST /raw, TTL 9600).
usage: python3 wprint.py ticket | hello"""
import sys, time, urllib.request, re
from prn import rows, render
HOST = 'http://taro-pc.local'
KEY = re.search(r'OTA_KEY "(.*)"', open(__file__.rsplit('/', 1)[0] + '/../firmware/taro_base/ota_key.h').read()).group(1)

def gsv(img):
    R = rows(img); wb = len(R[0]); h = len(R)
    return bytes([29, 118, 0x30, 0, wb, 0, h & 255, h >> 8]), b''.join(R)

def send(img, heat=(7, 140, 40), pause_ms=150, row_ms=0, label=None):
    pre = bytes([27, 64]) + ((label + '\n').encode() if label else b'') + bytes([27, 55, *heat])
    hdr, data = gsv(img)
    body = pre + hdr + data + bytes([27, 100, 4, 27, 55, 7, 80, 2])
    url = f'{HOST}/raw'
    r = urllib.request.urlopen(urllib.request.Request(url, data=body, method='POST',
                               headers={'Content-Type': 'application/octet-stream', 'X-Key': KEY, 'X-Pause-After': str(len(pre) + len(hdr)), 'X-Pause-Ms': str(pause_ms), 'X-Row-Bytes': str(len(hdr) and data and (img.width // 8)), 'X-Row-Ms': str(row_ms)}), timeout=30)
    print(r.read().decode().strip(), f'(~{len(body) * 10 / 9600:.0f}s at 9600)')
    while urllib.request.urlopen(f'{HOST}/busy', timeout=5).read().strip() == b'1': time.sleep(1)
    print(urllib.request.urlopen(f'{HOST}/log', timeout=5).read().decode().strip().splitlines()[-1])

def gs_star(img):
    """GS * x y d.. (define downloaded bit image, column-major, MSB = top) + GS / 0 (print it).
    Image is stored in the printer first and then printed in one continuous pass. x*y*8 <= 9600 B."""
    w = img.width; h = (img.height + 7) // 8 * 8
    from PIL import Image
    im = Image.new('1', (w, h), 1); im.paste(img, (0, 0))
    px = im.load(); x = w // 8; y = h // 8
    assert x <= 48 and y <= 255 and x * y * 8 <= 9600, (x, y)
    data = bytearray()
    for c in range(w):
        for j in range(y):
            b = 0
            for k in range(8):
                if px[c, j * 8 + k] == 0: b |= 0x80 >> k
            data.append(b)
    return bytes([29, 42, x, y]) + bytes(data) + bytes([29, 47, 0])

def send_bands(img, band_rows, heat=(7, 140, 40), label=None):
    body = bytes([27, 64]) + ((label + '\n').encode() if label else b'') + bytes([27, 55, *heat])
    for y0 in range(0, img.height, band_rows):
        body += gs_star(img.crop((0, y0, img.width, min(img.height, y0 + band_rows))))
    body += bytes([27, 100, 4, 27, 55, 7, 80, 2])
    r = urllib.request.urlopen(urllib.request.Request(f'{HOST}/raw', data=body, method='POST',
        headers={'Content-Type': 'application/octet-stream', 'X-Key': KEY}), timeout=30)
    print(r.read().decode().strip())
    while urllib.request.urlopen(f'{HOST}/busy', timeout=5).read().strip() == b'1': time.sleep(1)
    print(urllib.request.urlopen(f'{HOST}/log', timeout=5).read().decode().strip().splitlines()[-1])

def segmented(img, heat=(7, 140, 40), min_gap=2, band_wait=lambda h: 150 + h * 10, feed_wait=lambda k: 30 + k * 2):
    """Split at blank rows: blank runs -> ESC J n (feed, no data), ink runs -> own GS v 0.
    Each short band is buffered by the printer and printed in one go, so stop/start
    (which leaves a white gap) only happens on blank rows where it is invisible."""
    R = rows(img); wb = len(R[0]); H = len(R)
    blank = [not any(r) for r in R]
    import struct
    out = bytearray(); y = 0; bands = 0
    def chunk(b, pause): out.extend(struct.pack('<IH', len(b), pause) + b)
    chunk(bytes([27, 64, 27, 55, *heat]), 100)
    while y < H:
        if blank[y]:
            n = 0
            while y < H and blank[y]: n += 1; y += 1
            while n: k = min(n, 255); chunk(bytes([27, 74, k]), feed_wait(k)); n -= k
            continue
        y0 = y
        while y < H and not all(blank[y:y + min_gap]): y += 1
        band = R[y0:y]; h = len(band); bands += 1
        chunk(bytes([29, 118, 0x30, 0, wb, 0, h & 255, h >> 8]), 120)   # printer drops the first data bytes if they follow the header at once -> image shifted
        chunk(b''.join(band), band_wait(h))                              # let it finish printing before the next command
    chunk(bytes([27, 100, 4, 27, 55, 7, 80, 2]), 0)
    print(f'{bands} bands, {len(out)} B')
    return bytes(out)

def post(body):
    r = urllib.request.urlopen(urllib.request.Request(f'{HOST}/raw', data=body, method='POST',
        headers={'Content-Type': 'application/octet-stream', 'X-Key': KEY, 'X-Framed': '1'}), timeout=30)
    print(r.read().decode().strip())
    while urllib.request.urlopen(f'{HOST}/busy', timeout=5).read().strip() == b'1': time.sleep(1)
    print(urllib.request.urlopen(f'{HOST}/log', timeout=5).read().decode().strip().splitlines()[-1])

if __name__ == '__main__':
    what = sys.argv[1] if len(sys.argv) > 1 else 'hello'
    if what == 'hello':
        send(render('Привет, Яна! Wi-Fi', size=30))
    elif what == 'pace':      # same 120-row card slice: no pacing / +15 ms per row / faster heating (n1=11)
        import ticket
        t = ticket.ticket('../assets/cards/00_fool.jpg', '0', 'ШУТ', 'прямое положение', 'x', 'x')
        sl = t.crop((0, 80, 384, 200))
        send(sl, label='A 140/40 +0ms')
        send(sl, label='B 140/40 +15ms', row_ms=15)
        send(sl, heat=(11, 140, 40), label='C n1=11 140/40 +0ms')
    elif what == 'pacetext':  # text part under the card (skips show best there)
        import ticket
        t = ticket.ticket('../assets/cards/00_fool.jpg', '0', 'ШУТ', 'прямое положение',
            'Начало пути, лёгкость и доверие к миру. Время шагнуть в неизвестное без лишних раздумий.',
            'скажи «да» тому, что давно откладываешь.')
        sl = t.crop((0, 575, 384, t.height))
        send(sl, label='B +15ms', row_ms=15)
        send(sl, label='D +30ms', row_ms=30)
        send(sl, heat=(11, 140, 40), label='E n1=11 +15ms', row_ms=15)
    elif what == 'download':  # GS * download + GS / print: one continuous pass per <=200-row band
        import ticket
        t = ticket.ticket('../assets/cards/00_fool.jpg', '0', 'ШУТ', 'прямое положение',
            'Начало пути, лёгкость и доверие к миру. Время шагнуть в неизвестное без лишних раздумий.',
            'скажи «да» тому, что давно откладываешь.')
        send_bands(t.crop((0, 575, 384, 775)), 200, label='F GS* download 200 rows')
    elif what == 'seg':
        import ticket
        t = ticket.ticket('../assets/cards/00_fool.jpg', '0', 'ШУТ', 'прямое положение',
            'Начало пути, лёгкость и доверие к миру. Время шагнуть в неизвестное без лишних раздумий.',
            'скажи «да» тому, что давно откладываешь.')
        post(segmented(t))
    else:
        import ticket
        send(ticket.ticket('../assets/cards/00_fool.jpg', '0', 'ШУТ', 'прямое положение',
             'Начало пути, лёгкость и доверие к миру. Время шагнуть в неизвестное без лишних раздумий.',
             'скажи «да» тому, что давно откладываешь.'))
