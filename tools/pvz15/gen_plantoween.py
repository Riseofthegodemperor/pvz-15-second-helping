"""PvZ 1.5: build src/Lawn/PlantoweenImage.h from the Plant-o-ween holiday picture.

Usage (from the repo root):  python tools/pvz15/gen_plantoween.py tools/pvz15/plantoween.jpg

The picture's 9x5 checkered grid starts at (295, 142) and each tile is 35 x 35 pixels. It is
scaled so one tile is one lawn tile (80 x 100), saved as a JPEG and embedded. The game draws it
with its top-left at PLANTOWEEN_IMAGE_X, PLANTOWEEN_IMAGE_Y (Cheats.cpp), which this prints.
"""
import io
import os
import sys
from PIL import Image

GRID_X, GRID_Y, TILE_W, TILE_H = 295.0, 142.0, 35.0, 35.0

im = Image.open(sys.argv[1]).convert("RGB")
sx, sy = 80.0 / TILE_W, 100.0 / TILE_H
size = (round(im.width * sx), round(im.height * sy))
big = im.resize(size, Image.LANCZOS)
buf = io.BytesIO()
big.save(buf, "JPEG", quality=90)
data = buf.getvalue()
print("scaled to", size, "image top-left goes at", round(40 - GRID_X * sx), round(80 - GRID_Y * sy), "bytes", len(data))

out = os.path.join("src", "Lawn", "PlantoweenImage.h")
with open(out, "w", newline="\n") as f:
    f.write("// PvZ 1.5: the Plant-o-ween lawn picture (JPEG), written to userdata and loaded at runtime\n")
    f.write("// Made by tools/pvz15/gen_plantoween.py\n#pragma once\n#include <cstddef>\n")
    f.write("static const unsigned char kPlantoweenJpg[] = {\n")
    for i in range(0, len(data), 24):
        f.write(",".join(str(b) for b in data[i:i + 24]) + ",\n")
    f.write("};\nstatic const size_t kPlantoweenJpgSize = sizeof(kPlantoweenJpg);\n")
print("wrote", out)
