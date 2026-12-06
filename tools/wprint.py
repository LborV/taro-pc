"""Print on the Taro-PC printer through the panel over Wi-Fi (taro_base POST /raw, TTL 9600).
usage: python3 wprint.py ticket | hello"""
import sys, time, urllib.request, re
from prn import rows, render
HOST = 'http://taro-pc.local'
KEY = re.search(r'OTA_KEY "(.*)"', open(__file__.rsplit('/', 1)[0] + '/../firmware/taro_base/ota_key.h').read()).group(1)

def gsv(img):
    R = rows(img); wb = len(R[0]); h = len(R)
    return bytes([29, 118, 0x30, 0, wb, 0, h & 255, h >> 8]), b''.join(R)

def send(img, heat=(7, 140, 40), pause_ms=150):
    pre = b'\n' + bytes([27, 64]) + bytes([27, 55, *heat])
    hdr, data = gsv(img)
    body = pre + hdr + data + bytes([27, 100, 4, 27, 55, 7, 80, 2])
    url = f'{HOST}/raw'
    r = urllib.request.urlopen(urllib.request.Request(url, data=body, method='POST',
                               headers={'Content-Type': 'application/octet-stream', 'X-Key': KEY, 'X-Pause-After': str(len(pre) + len(hdr)), 'X-Pause-Ms': str(pause_ms)}), timeout=30)
    print(r.read().decode().strip(), f'(~{len(body) * 10 / 9600:.0f}s at 9600)')
    while urllib.request.urlopen(f'{HOST}/busy', timeout=5).read().strip() == b'1': time.sleep(1)
    print(urllib.request.urlopen(f'{HOST}/log', timeout=5).read().decode().strip().splitlines()[-1])

if __name__ == '__main__':
    what = sys.argv[1] if len(sys.argv) > 1 else 'hello'
    if what == 'hello':
        send(render('Привет, Яна! Wi-Fi', size=30))
    else:
        import ticket
        send(ticket.ticket('../assets/cards/00_fool.jpg', '0', 'ШУТ', 'прямое положение',
             'Начало пути, лёгкость и доверие к миру. Время шагнуть в неизвестное без лишних раздумий.',
             'скажи «да» тому, что давно откладываешь.'))
