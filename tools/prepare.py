"""Prepare everything the Taro-PC firmware reads from microSD into ./sd/
  sd/cards.tsv                 card texts (from data/cards.json)
  sd/img/<id>.png, back.png    240x400 amber 2-colour dithered card images for the screen
  sd/print/<id>/*.tb           1-bit strips for tickets (art, mini, name, meanings, advice, spread lines)
  sd/print/common/*.tb         title, date digits, labels, answers
  sd/sfx/*.wav                 click, floppy chatter, beep, start chord (synthesised, 22050 Hz mono)
.tb = b'TB' + u16 width + u16 height + rows (MSB-left, 1 = black).
usage: python3 tools/prepare.py [--only id,id]"""
import json, math, os, random, struct, sys, wave
from pathlib import Path
from PIL import Image, ImageDraw, ImageEnhance, ImageFont, ImageOps

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / 'sd'
D = '/usr/share/fonts/truetype/dejavu/'
W = 384
BG = (8, 8, 8); AMBER = (248, 164, 0)

def font(name, size): return ImageFont.truetype(D + name, size)

# ---------------- 1-bit strips
def save_tb(img, path):
    img = img.convert('1')
    w = (img.width + 7) // 8 * 8
    if w != img.width:
        p = Image.new('1', (w, img.height), 1); p.paste(img, (0, 0)); img = p
    data = bytes(255 - b for b in img.tobytes())           # PIL: 1 = white; printer: 1 = black
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(b'TB' + struct.pack('<HH', img.width, img.height) + data)

def text_img(lines, f, align='left', line_h=None, maxw=W - 16):
    d = ImageDraw.Draw(Image.new('L', (1, 1)))
    line_h = line_h or int(f.size * 1.3)
    widths = [d.textlength(l, font=f) for l in lines]
    w = min(maxw, int(max(widths)) + 4) if lines else 8
    img = Image.new('L', (w, line_h * len(lines) + 4), 255); dr = ImageDraw.Draw(img)
    for i, l in enumerate(lines):
        x = (w - widths[i]) / 2 if align == 'center' else 0
        dr.text((x, i * line_h), l, font=f, fill=0)
    return img.point(lambda v: 0 if v < 170 else 255)       # AA then threshold: slightly fatter strokes print better

def wrap(text, f, maxw=W - 16):
    d = ImageDraw.Draw(Image.new('L', (1, 1))); out, line = [], ''
    for word in text.split():
        t = (line + ' ' + word).strip()
        if d.textlength(t, font=f) <= maxw: line = t
        else: out.append(line); line = word
    if line: out.append(line)
    return out

def fit_line(text, fname, sizes, maxw=W - 16):
    d = ImageDraw.Draw(Image.new('L', (1, 1)))
    for s in sizes:
        f = font(fname, s)
        if d.textlength(text, font=f) <= maxw: return f
    return font(fname, sizes[-1])

def art(path, width, rev):
    im = Image.open(path).convert('L')
    if rev: im = im.rotate(180)
    im = im.resize((width, round(im.height * width / im.width)), Image.LANCZOS)
    im = ImageOps.autocontrast(im, cutoff=1)
    im = ImageEnhance.Brightness(im).enhance(1.12)
    return im.convert('1', dither=Image.FLOYDSTEINBERG)

# ---------------- screen images
def screen_png(src, dst):
    im = Image.open(src).convert('L')
    im = ImageOps.fit(im, (240, 400), Image.LANCZOS, centering=(0.5, 0.5))
    im = ImageOps.autocontrast(im, cutoff=1)
    bw = im.convert('1', dither=Image.FLOYDSTEINBERG)
    p = Image.eval(bw, lambda v: 1 if v else 0).convert('P'); p.putpalette(list(BG) + list(AMBER) + [0] * 762)
    dst.parent.mkdir(parents=True, exist_ok=True)
    p.save(dst, optimize=True, bits=1)

def card_back(dst):
    im = Image.new('L', (240, 400), 0); d = ImageDraw.Draw(im)
    d.rectangle((4, 4, 235, 395), outline=255, width=3); d.rectangle((12, 12, 227, 387), outline=255, width=1)
    rnd = random.Random(7)
    for _ in range(140):                                       # star field
        x, y = rnd.randint(18, 222), rnd.randint(18, 382)
        if 120 < y < 280 and 50 < x < 190: continue
        r = rnd.choice((1, 1, 1, 2)); d.ellipse((x - r, y - r, x + r, y + r), fill=255)
    cx, cy = 120, 200                                          # crescent moon + ring
    d.ellipse((cx - 62, cy - 62, cx + 62, cy + 62), outline=255, width=2)
    d.ellipse((cx - 44, cy - 44, cx + 44, cy + 44), fill=255)
    d.ellipse((cx - 30, cy - 52, cx + 52, cy + 34), fill=0)
    for a in range(0, 360, 30):
        x1, y1 = cx + 70 * math.cos(math.radians(a)), cy + 70 * math.sin(math.radians(a))
        x2, y2 = cx + 84 * math.cos(math.radians(a)), cy + 84 * math.sin(math.radians(a))
        d.line((x1, y1, x2, y2), fill=255, width=2)
    f = font('DejaVuSerif-Bold.ttf', 30)
    t = 'ТАРО-ПК'; w = d.textlength(t, font=f); d.text(((240 - w) / 2, 330), t, font=f, fill=255)
    p = Image.eval(im.convert('1'), lambda v: 1 if v else 0).convert('P'); p.putpalette(list(BG) + list(AMBER) + [0] * 762)
    p.save(dst, optimize=True, bits=1)

# ---------------- sounds
def wav(path, samples, rate=22050):
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate)
        w.writeframes(b''.join(struct.pack('<h', max(-32767, min(32767, int(s * 32767)))) for s in samples))

def sounds(dst):
    R = 22050; rnd = random.Random(1)
    click = [rnd.uniform(-1, 1) * math.exp(-i / (R * 0.003)) * 0.8 for i in range(int(R * 0.03))]
    wav(dst / 'click.wav', click)
    beep = [0.5 * math.sin(2 * math.pi * 1760 * i / R) * min(1, i / 200, (int(R * 0.12) - i) / 400) for i in range(int(R * 0.12))]
    wav(dst / 'beep.wav', beep)
    n = int(R * 1.5); fl = []; lp = 0.0
    for i in range(n):                                         # floppy: stepper ticks + head whirr
        t = i / R
        tick = math.exp(-((t * 14) % 1) * 40) * (1 if int(t * 14) % 5 else 1.6)
        lp += (rnd.uniform(-1, 1) - lp) * 0.08
        hum = 0.25 * math.sin(2 * math.pi * 300 * t) * (0.5 + 0.5 * math.sin(2 * math.pi * 3 * t))
        fl.append(0.45 * tick * rnd.uniform(-1, 1) + 0.18 * lp + 0.08 * hum)
    wav(dst / 'floppy.wav', fl)
    n = int(R * 1.6); ch = []
    for i in range(n):                                         # start chord: C-E-G-C, soft square-ish
        t = i / R; env = min(1, t / 0.02) * math.exp(-t * 2.2)
        s = sum(math.copysign(1, math.sin(2 * math.pi * f * t)) * 0.08 + 0.12 * math.sin(2 * math.pi * f * t)
                for f in (261.6, 329.6, 392.0, 523.3))
        ch.append(s * env * 0.9)
    wav(dst / 'chord.wav', ch)

# ---------------- spread texts (firmware builds the same strings for the screen from cards.tsv / summary.tsv)
LEADS = ('Утром тебя ждёт', 'Днём тебя ждёт', 'Вечером тебя ждёт')
def period_text(pos, key, meaning): return f'{LEADS[pos]}: {key[:1].lower() + key[1:]}. {meaning}'
SUMMARY = {
    'r0': 'Все карты легли прямо: день обещает быть ясным и открытым, многое сложится само.',
    'r1': 'Одна карта перевёрнута: день в целом добрый, но в одном деле будь внимательнее.',
    'r2': 'Две карты перевёрнуты: день потребует терпения, не торопись и не спорь с обстоятельствами.',
    'r3': 'Все карты перевёрнуты: это день для отдыха и тишины, большие решения лучше отложить.',
    'maj': 'Старшие арканы говорят, что события дня важнее, чем кажутся. Прислушайся к знакам.',
    'wands': 'Жезлы задают тон: много энергии, идей и движения. Действуй смело.',
    'cups': 'Кубки задают тон: день про чувства, близких людей и тепло.',
    'swords': 'Мечи задают тон: день про мысли, разговоры и решения. Говори прямо, но мягко.',
    'pents': 'Пентакли задают тон: день про дела, деньги и заботу о себе.',
    'mix': 'Масти разные: день будет разнообразным, найди в нём время для себя.',
}

# ---------------- main
def main():
    only = None
    if '--only' in sys.argv: only = set(sys.argv[sys.argv.index('--only') + 1].split(','))
    cards = json.loads((ROOT / 'data/cards.json').read_text())
    OUT.mkdir(exist_ok=True)
    with open(OUT / 'cards.tsv', 'w') as f:
        f.write('# id\tnum\tname\tup\trev\tkey_up\tkey_rev\tadvice\tyes_up\tyes_rev\n')
        for c in cards:
            f.write('\t'.join(c[k].replace('\t', ' ').replace('\n', ' ') for k in
                              ('id', 'num', 'name', 'up', 'rev', 'key_up', 'key_rev', 'advice', 'yes_up', 'yes_rev')) + '\n')
    # common strips
    cm = OUT / 'print/common'
    save_tb(text_img(['· ТАРО-ПК ·'], font('DejaVuSerif-Bold.ttf', 30), 'center'), cm / 'title.tb')
    fd = font('DejaVuSans-Bold.ttf', 20)
    for ch in '0123456789': save_tb(text_img([ch], fd, line_h=26), cm / f'd{ch}.tb')
    save_tb(text_img(['.'], fd, line_h=26), cm / 'ddot.tb')
    fp = font('DejaVuSans-Bold.ttf', 22)
    save_tb(text_img(['прямое положение'], fp, 'center'), cm / 'pos_up.tb')
    save_tb(text_img(['перевёрнутое положение'], fp, 'center'), cm / 'pos_rev.tb')
    save_tb(text_img(['РАСКЛАД НА ДЕНЬ'], font('DejaVuSerif-Bold.ttf', 28), 'center'), cm / 'spread.tb')
    for i, l in enumerate(('УТРО', 'ДЕНЬ', 'ВЕЧЕР')): save_tb(text_img([l], font('DejaVuSerif-Bold.ttf', 24)), cm / f'lbl{i}.tb')
    save_tb(text_img(['Ответ карт:'], font('DejaVuSans-Bold.ttf', 26), 'center'), cm / 'ask.tb')
    for k, t in (('yes', 'ДА'), ('no', 'НЕТ'), ('maybe', 'ВОЗМОЖНО')):
        save_tb(text_img([t], fit_line(t, 'DejaVuSerif-Bold.ttf', (72, 60, 52)), 'center'), cm / f'ans_{k}.tb')
    (OUT / 'img').mkdir(parents=True, exist_ok=True); card_back(OUT / 'img/back.png')
    with open(OUT / 'summary.tsv', 'w') as f:
        for k, v in SUMMARY.items(): f.write(f'{k}\t{v}\n')
    sb = font('DejaVuSans-Bold.ttf', 22)
    for k, v in SUMMARY.items(): save_tb(text_img(wrap(v, sb), sb), cm / f'sum_{k}.tb')
    save_tb(text_img(['ИТОГ ДНЯ'], font('DejaVuSerif-Bold.ttf', 28), 'center'), cm / 'sum_title.tb')
    sounds(OUT / 'sfx')
    body = font('DejaVuSans-Bold.ttf', 22); adv = font('DejaVuSans-Bold.ttf', 24)
    for c in cards:
        if only and c['id'] not in only: continue
        src = ROOT / f'assets/cards/{c["id"]}.jpg'
        cd = OUT / 'print' / c['id']
        for rev in (False, True):
            sfx = 'rev' if rev else 'up'
            save_tb(art(src, 300, rev), cd / f'art_{sfx}.tb')
            save_tb(art(src, 120, rev), cd / f'mini_{sfx}.tb')
            save_tb(art(src, 240, rev), cd / f'mid_{sfx}.tb')      # spread: three cards stacked vertically
            save_tb(text_img(wrap(c['rev' if rev else 'up'], body), body), cd / f'{sfx}.tb')
            key = c['key_rev' if rev else 'key_up']
            for pos in range(3):
                save_tb(text_img(wrap(period_text(pos, key, c['rev' if rev else 'up']), body), body), cd / f'p{pos}_{sfx}.tb')
            save_tb(text_img(wrap(key, body), body, 'center'), cd / f'k{sfx}.tb')
        title = f'{c["num"]} · {c["name"]}' if c['num'] else c['name']
        save_tb(text_img([title], fit_line(title, 'DejaVuSerif-Bold.ttf', (30, 27, 24, 21)), 'center'), cd / 'name.tb')
        save_tb(text_img(wrap('Совет дня: ' + c['advice'], adv), adv), cd / 'adv.tb')
        screen_png(src, OUT / 'img' / f'{c["id"]}.png')
        print(c['id'], end=' ', flush=True)
    print('\ndone:', sum(f.stat().st_size for f in OUT.rglob('*') if f.is_file()) // 1024, 'KB in', OUT)

if __name__ == '__main__':
    main()
