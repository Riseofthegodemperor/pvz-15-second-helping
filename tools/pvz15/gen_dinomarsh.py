"""PvZ 1.5: build src/Lawn/DinoMarshImage.h from Danny's Dino Marsh lawn picture.

Usage (from the repo root):  python tools/pvz15/gen_dinomarsh.py <picture>

The picture's 9x5 tile grid starts at (45.7, 53) and each tile is 49.43 x 59.2 pixels. It is
scaled so one tile is exactly one lawn tile (80 x 100), saved as a JPEG and embedded. The game
draws it with its top-left at DINO_IMAGE_X, DINO_IMAGE_Y (DinoMarsh.cpp), which puts the first
tile on grid column 0, row 0.
"""
import io
import os
import sys
from PIL import Image

GRID_X, GRID_Y, TILE_W, TILE_H = 45.7, 53.0, 49.43, 59.2

src = sys.argv[1]
im = Image.open(src).convert("RGB")
sx, sy = 80.0 / TILE_W, 100.0 / TILE_H
size = (round(im.width * sx), round(im.height * sy))
big = im.resize(size, Image.LANCZOS)
buf = io.BytesIO()
big.save(buf, "JPEG", quality=90)
data = buf.getvalue()
print("scaled to", size, "image top-left goes at", round(40 - GRID_X * sx), round(80 - GRID_Y * sy), "bytes", len(data))

out = os.path.join("src", "Lawn", "DinoMarshImage.h")
with open(out, "w", newline="\n") as f:
    f.write("// PvZ 1.5: the Dino Marsh lawn picture (JPEG), written to userdata and loaded at runtime\n")
    f.write("// Made by tools/pvz15/gen_dinomarsh.py\n#pragma once\n#include <cstddef>\n")
    f.write("static const unsigned char kDinoMarshJpg[] = {\n")
    for i in range(0, len(data), 24):
        f.write(",".join(str(b) for b in data[i:i + 24]) + ",\n")
    f.write("};\nstatic const size_t kDinoMarshJpgSize = sizeof(kDinoMarshJpg);\n")
print("wrote", out)
