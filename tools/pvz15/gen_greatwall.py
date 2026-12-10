"""PvZ 1.5: build src/Lawn/GreatWallImage.h from Danny's Great Wall lawn picture.

Usage (from the repo root):  python tools/pvz15/gen_greatwall.py tools/pvz15/great_wall_map.jpg

The picture's 9x5 stone grid starts at (106, 90) and each tile is 35.9 x 43.5 pixels. It is
scaled so one tile is one lawn tile (80 x 100), saved as a JPEG and embedded. The game draws it
with its top-left at GREAT_WALL_IMAGE_X, GREAT_WALL_IMAGE_Y (Cheats.cpp).
"""
import io
import os
import sys
from PIL import Image

GRID_X, GRID_Y, TILE_W, TILE_H = 106.0, 90.0, 35.9, 43.5

im = Image.open(sys.argv[1]).convert("RGB")
sx, sy = 80.0 / TILE_W, 100.0 / TILE_H
size = (round(im.width * sx), round(im.height * sy))
big = im.resize(size, Image.LANCZOS)
buf = io.BytesIO()
big.save(buf, "JPEG", quality=90)
data = buf.getvalue()
print("scaled to", size, "image top-left goes at", round(40 - GRID_X * sx), round(80 - GRID_Y * sy), "bytes", len(data))

out = os.path.join("src", "Lawn", "GreatWallImage.h")
with open(out, "w", newline="\n") as f:
    f.write("// PvZ 1.5: the Great Wall lawn picture (JPEG), written to userdata and loaded at runtime\n")
    f.write("// Made by tools/pvz15/gen_greatwall.py\n#pragma once\n#include <cstddef>\n")
    f.write("static const unsigned char kGreatWallJpg[] = {\n")
    for i in range(0, len(data), 24):
        f.write(",".join(str(b) for b in data[i:i + 24]) + ",\n")
    f.write("};\nstatic const size_t kGreatWallJpgSize = sizeof(kGreatWallJpg);\n")
print("wrote", out)
