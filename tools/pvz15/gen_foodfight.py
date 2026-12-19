"""PvZ 1.5: build src/Lawn/FoodFightImage.h from the Food Fight holiday picture (Thanksgiving).

Usage (from the repo root):  python tools/pvz15/gen_foodfight.py tools/pvz15/food_fight.webp

The picture's 9x5 checkered grid starts at (272, 98) and each tile is 42 x 50 pixels. It is
scaled so one tile is one lawn tile (80 x 100), saved as a JPEG and embedded. The game draws it
with its top-left at FOOD_FIGHT_IMAGE_X, FOOD_FIGHT_IMAGE_Y (Cheats.cpp), which this prints.
"""
import io
import os
import sys
from PIL import Image

GRID_X, GRID_Y, TILE_W, TILE_H = 272.0, 98.0, 42.0, 50.0

im = Image.open(sys.argv[1]).convert("RGB")
sx, sy = 80.0 / TILE_W, 100.0 / TILE_H
size = (round(im.width * sx), round(im.height * sy))
big = im.resize(size, Image.LANCZOS)
buf = io.BytesIO()
big.save(buf, "JPEG", quality=90)
data = buf.getvalue()
print("scaled to", size, "image top-left goes at", round(40 - GRID_X * sx), round(80 - GRID_Y * sy), "bytes", len(data))

out = os.path.join("src", "Lawn", "FoodFightImage.h")
with open(out, "w", newline="\n") as f:
    f.write("// PvZ 1.5: the Food Fight lawn picture (JPEG), written to userdata and loaded at runtime\n")
    f.write("// Made by tools/pvz15/gen_foodfight.py\n#pragma once\n#include <cstddef>\n")
    f.write("static const unsigned char kFoodFightJpg[] = {\n")
    for i in range(0, len(data), 24):
        f.write(",".join(str(b) for b in data[i:i + 24]) + ",\n")
    f.write("};\nstatic const size_t kFoodFightJpgSize = sizeof(kFoodFightJpg);\n")
print("wrote", out)
