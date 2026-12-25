"""Ubah hingga 5 foto menjadi data/p0.jpg..p4.jpg (128x160, baseline JPEG).
Pakai: python tools/convert_foto.py foto1.jpg foto2.png ...   (butuh: pip install pillow)"""
import sys
from pathlib import Path
from PIL import Image, ImageOps

out = Path(__file__).resolve().parent.parent / "data"
out.mkdir(exist_ok=True)
for i, src in enumerate(sys.argv[1:6]):
    img = ImageOps.exif_transpose(Image.open(src)).convert("RGB")
    ImageOps.fit(img, (128, 160)).save(out / f"p{i}.jpg", quality=85, progressive=False)
    print(src, "->", f"data/p{i}.jpg")
