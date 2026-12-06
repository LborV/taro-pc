"""Upload ./sd/ to the panel's microSD over Wi-Fi (PUT /sd), skipping files unchanged since the last sync.
usage: python3 tools/sd_sync.py [--all] [host]"""
import hashlib, json, re, sys, time, urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SD = ROOT / 'sd'
STATE = ROOT / 'out/sd_sync_state.json'
KEY = re.search(r'OTA_KEY "(.*)"', (ROOT / 'firmware/taro_base/ota_key.h').read_text()).group(1)

def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    host = 'http://' + (args[0] if args else 'taro-pc.local')
    state = {} if '--all' in sys.argv or not STATE.exists() else json.loads(STATE.read_text())
    files = sorted(p for p in SD.rglob('*') if p.is_file())
    todo = []
    for p in files:
        rel = '/' + p.relative_to(SD).as_posix()
        h = hashlib.md5(p.read_bytes()).hexdigest()
        if state.get(rel) != h: todo.append((rel, p, h))
    print(f'{len(todo)} of {len(files)} files to upload')
    t0 = time.time(); total = 0
    for i, (rel, p, h) in enumerate(todo):
        body = p.read_bytes()
        for attempt in range(3):
            try:
                urllib.request.urlopen(urllib.request.Request(f'{host}/sd', data=body, method='PUT',
                    headers={'Content-Type': 'application/octet-stream', 'X-Key': KEY, 'X-Path': rel}), timeout=30).read()
                break
            except Exception as e:
                if attempt == 2: raise
                time.sleep(1)
        state[rel] = h; total += len(body)
        if i % 25 == 0 or i == len(todo) - 1:
            print(f'  {i + 1}/{len(todo)} {rel}  {total // 1024} KB, {time.time() - t0:.0f}s', flush=True)
            STATE.parent.mkdir(exist_ok=True); STATE.write_text(json.dumps(state))
    STATE.write_text(json.dumps(state))
    try: print(urllib.request.urlopen(f'{host}/reload?key={KEY}', timeout=10).read().decode().strip())
    except Exception as e: print('reload:', e)

if __name__ == '__main__':
    main()
