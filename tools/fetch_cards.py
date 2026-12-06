#!/usr/bin/env python3
"""Download RWS 1909 card scans from Wikimedia Commons into assets/cards/<id>.jpg.
Writes the resolved file names to out/card_files.json."""
import json, os, sys, time, urllib.parse, urllib.request
from io import BytesIO
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DST = os.path.join(ROOT, "assets", "cards")
UA = "taro-pc/0.1 (personal project; gift device)"
MAJ = ["Fool", "Magician", "High_Priestess", "Empress", "Emperor", "Hierophant", "Lovers",
       "Chariot", "Strength", "Hermit", "Wheel_of_Fortune", "Justice", "Hanged_Man", "Death",
       "Temperance", "Devil", "Tower", "Star", "Moon", "Sun", "Judgement", "World"]
ALT = {6: ["TheLovers.jpg", "RWS_Tarot_06_Lovers.jpg"]}


def cards():
    for i, n in enumerate(MAJ):
        yield f"maj{i:02d}", ALT.get(i, [f"RWS_Tarot_{i:02d}_{n}.jpg"])
    for suit, pre in (("wands", "Wands"), ("cups", "Cups"), ("swords", "Swords"), ("pents", "Pents")):
        for k in range(1, 15):
            yield f"{suit}{k:02d}", [f"{pre}{k:02d}.jpg"]


def get(url):
    req = urllib.request.Request(url, headers={"User-Agent": UA})
    for attempt in range(4):
        try:
            with urllib.request.urlopen(req, timeout=60) as r:
                return r.read(), r.headers.get("Content-Type", "")
        except urllib.error.HTTPError as e:
            if e.code == 429 or e.code >= 500:
                time.sleep(5 * (attempt + 1)); continue
            raise
    raise RuntimeError("retries exhausted")


def ok(data):
    if len(data) < 50_000 or data[:3] != b"\xff\xd8\xff":
        return False
    im = Image.open(BytesIO(data)); return im.height > im.width


def main():
    os.makedirs(DST, exist_ok=True)
    out, bad = {}, []
    for cid, names in cards():
        path = os.path.join(DST, cid + ".jpg")
        if os.path.exists(path) and ok(open(path, "rb").read()) and cid not in sys.argv[1:]:
            out[cid] = names[0]; continue
        for n in names:
            try:
                data, ct = get("https://commons.wikimedia.org/wiki/Special:FilePath/" + urllib.parse.quote(n))
            except Exception as e:
                print(cid, n, "ERR", e, flush=True); time.sleep(1); continue
            time.sleep(1)
            if ok(data):
                open(path, "wb").write(data); out[cid] = n
                print(cid, n, len(data), flush=True); break
            print(cid, n, "BAD", ct, len(data), flush=True)
        else:
            bad.append(cid)
    json.dump(out, open(os.path.join(ROOT, "out", "card_files.json"), "w"), indent=1)
    print("done", len(out), "bad", bad)


if __name__ == "__main__":
    main()
