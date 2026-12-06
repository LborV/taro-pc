"""Build framed print jobs (same recipe as wprint.segmented) and upload them to the panel's microSD.
usage: python3 make_jobs.py   -> /jobs/c_<id>_<up|rev>.job"""
import urllib.request
from PIL import Image
import ticket, wprint

CARDS = [
    ('00_fool', '0', 'ШУТ',
     'Начало пути, лёгкость и доверие к миру. Время шагнуть в неизвестное без лишних раздумий.',
     'Безрассудство и спешка. Остановись и посмотри под ноги, прежде чем прыгать.',
     'скажи «да» тому, что давно откладываешь.'),
    ('19_sun', 'XIX', 'СОЛНЦЕ',
     'Радость, ясность и успех. Всё складывается легко, а тепло, которое ты отдаёшь, возвращается вдвойне.',
     'Радость приглушена облаками. Свет никуда не делся — дай себе время его заметить.',
     'выйди на свет и позволь себе порадоваться.'),
]

def card_path(cid, rev):
    p = f'../assets/cards/{cid}.jpg'
    if not rev: return p
    out = f'../out/{cid}_rev.jpg'; Image.open(p).rotate(180).save(out); return out

def upload(path, body):
    r = urllib.request.urlopen(urllib.request.Request(f'{wprint.HOST}/sd', data=body, method='PUT',
        headers={'Content-Type': 'application/octet-stream', 'X-Key': wprint.KEY, 'X-Path': path}), timeout=60)
    return r.read().decode().strip()

if __name__ == '__main__':
    for cid, num, name, up, rev, advice in CARDS:
        for r in (False, True):
            img = ticket.ticket(card_path(cid, r), num, name, 'перевёрнутое положение' if r else 'прямое положение',
                                rev if r else up, advice)
            job = wprint.segmented(img)
            path = f'/jobs/c_{cid}_{"rev" if r else "up"}.job'
            print(path, len(job), upload(path, job))
    print(urllib.request.urlopen(f'{wprint.HOST}/sd', timeout=10).read().decode())
