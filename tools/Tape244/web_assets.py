"""Tape-244: turns the renderer's output (Tape244Render assets <dir>) into the web app's assets:
backgrounds as JPEG, the knob filmstrips, cassettes, spines and the rack as WebP, everything else as PNG, plus layout.json and the icons."""
import json, os, shutil, sys
from PIL import Image

src, dst = sys.argv[1], sys.argv[2]
os.makedirs(dst, exist_ok=True)
for f in os.listdir(dst):
    os.remove(os.path.join(dst, f))
for f in sorted(os.listdir(src)):
    p = os.path.join(src, f)
    if f.startswith('bg-'):
        Image.open(p).convert('RGB').save(os.path.join(dst, f[:-4] + '.jpg'), quality=86, optimize=True, progressive=True)
    elif f.startswith(('knob-', 'cassette-', 'spine-', 'rack', 'piano-')):
        Image.open(p).save(os.path.join(dst, f[:-4] + '.webp'), quality=88, method=6)
    else:
        shutil.copy(p, os.path.join(dst, f))
# the suite's typeface, for the songs drawer and the messages
for f in ('OldStandard-Regular.ttf', 'OldStandard-Bold.ttf'):
    shutil.copy(os.path.join(os.path.dirname(__file__), '..', '..', 'Resources', f), os.path.join(dst, f))
total = sum(os.path.getsize(os.path.join(dst, f)) for f in os.listdir(dst))
print(f'{len(os.listdir(dst))} files, {total / 1e6:.1f} MB')
