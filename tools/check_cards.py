#!/usr/bin/env python3
"""Validate data/cards.json and assets/cards/<id>.jpg."""
import collections, json, os, sys
from PIL import Image, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
cards = json.load(open(os.path.join(ROOT, "data", "cards.json"), encoding="utf-8"))
FIELDS = ["id", "num", "name", "up", "rev", "key_up", "key_rev", "advice", "yes_up", "yes_rev", "file"]
LIM = {"name": (1, 22), "up": (80, 130), "rev": (80, 130), "key_up": (1, 18), "key_rev": (1, 18),
       "advice": (25, 55)}
font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 20)
probs = []
if len(cards) != 78: probs.append(f"count {len(cards)}")
if len({c["id"] for c in cards}) != len(cards): probs.append("duplicate ids")
yes = collections.Counter()
for c in cards:
    for f in FIELDS:
        if f not in c: probs.append(f"{c.get('id')}: missing {f}")
    for f, (lo, hi) in LIM.items():
        n = len(c[f])
        if not lo <= n <= hi: probs.append(f"{c['id']}.{f} len {n}: {c[f]}")
    for f in ("key_up", "key_rev", "advice"):
        if c[f] != c[f].lower() and f != "advice": probs.append(f"{c['id']}.{f} not lowercase")
    if c["advice"][0] != c["advice"][0].lower() or c["advice"].endswith("."):
        probs.append(f"{c['id']}.advice format")
    for f in ("yes_up", "yes_rev"):
        if c[f] not in ("ДА", "НЕТ", "ВОЗМОЖНО"): probs.append(f"{c['id']}.{f} bad")
        yes[c[f]] += 1
    text = "".join(str(c[f]) for f in FIELDS if f != "file")
    for ch in set(text):
        if not font.getmask(ch).getbbox() and ch != " " or ord(ch) > 0x2122:
            probs.append(f"{c['id']}: glyph {ch!r}")
    p = os.path.join(ROOT, "assets", "cards", c["id"] + ".jpg")
    try:
        with Image.open(p) as im:
            im.verify()
        with Image.open(p) as im:
            if im.height <= im.width: probs.append(f"{c['id']}: not portrait")
    except Exception as e:
        probs.append(f"{c['id']}: image {e}")
print("cards", len(cards), "distribution", dict(yes),
      {k: f"{100*v/sum(yes.values()):.0f}%" for k, v in yes.items()})
print("\n".join(probs) or "ALL OK")
sys.exit(1 if probs else 0)
