#!/usr/bin/env python3
"""The pictures that open the book's chapters: fetch each one from its museum, crop it and save it to site/book/plates.

    uv run --with pillow python tools/gen-plates.py [chapter ...]

book/plates.json has the works, all CC0, with the crop as centre x, centre y and width, in parts of the picture. `paper`
turns paper that has yellowed back to white; nothing else about a picture is changed."""
import io, json, os, sys, urllib.request
from PIL import Image

SIZE = (1600, 800)


def whiten(im):
    """Paper is the commonest light colour in a print. Scale each channel so that it lands on white."""
    px = sorted(im.resize((200, 100)).get_flattened_data(), key=sum)
    light = px[int(len(px) * .55):int(len(px) * .95)]
    paper = [sorted(p[k] for p in light)[len(light) // 2] for k in range(3)]
    return Image.merge("RGB", [c.point([min(255, round(v * 250 / paper[k])) for v in range(256)]) for k, c in enumerate(im.split())])


os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
os.makedirs("site/book/plates", exist_ok=True)
for name, art in json.load(open("book/plates.json")).items():
    if sys.argv[1:] and name not in sys.argv[1:]:
        continue
    ask = urllib.request.Request(art["image"], headers={"User-Agent": "Mozilla/5.0 gen-plates"})
    im = Image.open(io.BytesIO(urllib.request.urlopen(ask, timeout=60).read())).convert("RGB")
    cx, cy, w = art["crop"]
    wide = w * im.width
    high = wide * SIZE[1] / SIZE[0]
    x = min(max(cx * im.width - wide / 2, 0), im.width - wide)
    y = min(max(cy * im.height - high / 2, 0), im.height - high)
    im = im.crop((int(x), int(y), int(x + wide), int(y + high)))
    im = (whiten(im) if art["paper"] else im).resize(SIZE, Image.LANCZOS)
    out = f"site/book/plates/{name}.jpg"      # not WebP: Chrome unpacks those into the PDF, 34 MB of it
    im.save(out, quality=80, optimize=True, progressive=True)
    print(out, os.path.getsize(out) // 1024, "KB")
