"""PvZ 1.5: build src/Lawn/HolidayImage.h from the Blizzard holiday picture (snowy night roof).

Usage (from the repo root):  python tools/pvz15/gen_holiday.py tools/pvz15/holiday_blizzard.webp

The picture is scaled to 600 tall (the height of a lawn background) and the middle 1400 pixels
are kept (moved one tile right, so the wall reaches the first column), so it covers the whole board like IMAGE_BACKGROUND6BOSS. The game draws it at
(-BOARD_OFFSET, 0) (Cheats_DrawHolidayBackdrop in Cheats.cpp).
"""
import io
import os
import sys
from PIL import Image

W, H = 1400, 600
SHIFT_X = 80   # v2.24: one lawn tile, so the wall starts under the first column (the pots were off its left edge)

im = Image.open(sys.argv[1]).convert("RGB")
scale = max(W / im.width, H / im.height)
big = im.resize((round(im.width * scale), round(im.height * scale)), Image.LANCZOS)
left = min((big.width - W) // 2 + SHIFT_X, big.width - W)
top = (big.height - H) // 2
big = big.crop((left, top, left + W, top + H))
buf = io.BytesIO()
big.save(buf, "JPEG", quality=90)
data = buf.getvalue()
print("scaled and cut to", big.size, "bytes", len(data))

out = os.path.join("src", "Lawn", "HolidayImage.h")
with open(out, "w", newline="\n") as f:
    f.write("// PvZ 1.5: the Blizzard holiday lawn picture (JPEG), written to userdata and loaded at runtime\n")
    f.write("// Made by tools/pvz15/gen_holiday.py\n#pragma once\n#include <cstddef>\n")
    f.write("static const unsigned char kHolidayJpg[] = {\n")
    for i in range(0, len(data), 24):
        f.write(",".join(str(b) for b in data[i:i + 24]) + ",\n")
    f.write("};\nstatic const size_t kHolidayJpgSize = sizeof(kHolidayJpg);\n")
print("wrote", out)
