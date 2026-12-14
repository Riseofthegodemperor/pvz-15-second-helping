#!/usr/bin/env python3
"""PvZ 1.5: rebuild src/Lawn/ModArtData.h from the PNGs in mod-art/.

Every mod-art/<name>.png becomes a built-in picture called <name> (what ModArt_Get("<name>")
asks for). The order is kept the same as the existing header where possible; new names are
added at the end in alphabetical order.

For plant art images listed in PLANT_ART_VARIANTS, the script auto-resizes from the
full-size source PNG and packs three sized variants: lawn (canvas display), _sm (seed
packet icon), and _al (almanac view). The source PNG is NOT packed at full size.

Usage (from the repo root):  python tools/pvz15/gen_modart.py
"""
import io
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ART_DIR = os.path.join(ROOT, "mod-art")
HEADER = os.path.join(ROOT, "src", "Lawn", "ModArtData.h")
PNG_MAGIC = b"\x89PNG\r\n\x1a\n"

# Plant art images that need auto-sized variants.
# Key = source file base name (in mod-art/).
# Value = list of (packed_name, max_width_px, max_height_px_or_None).
# _sm uses fit-within 42×58 (seed packet portrait window); others keep aspect ratio.
PLANT_ART_VARIANTS = {
    "solar_pea":          [("solar_pea", 70, None), ("solar_pea_sm", 42, 58), ("solar_pea_al", 100, None)],
    "lunar_shroom":       [("lunar_shroom", 70, None), ("lunar_shroom_sm", 42, 58), ("lunar_shroom_al", 100, None)],
    "mirror_pea":         [("mirror_pea", 70, None), ("mirror_pea_sm", 42, 58), ("mirror_pea_al", 100, None)],
    "blackberry_cannon":  [("blackberry_cannon", 70, None), ("blackberry_cannon_sm", 42, 58), ("blackberry_cannon_al", 100, None)],
}

# All variant packed names (not stored as source files in mod-art/)
_VARIANT_NAMES = {v[0] for variants in PLANT_ART_VARIANTS.values() for v in variants}
# Source names that are expanded into variants (not packed directly)
_SOURCE_NAMES = set(PLANT_ART_VARIANTS.keys())


def _get_pil():
    try:
        from PIL import Image
        return Image
    except ImportError:
        sys.exit("Pillow not found. Install it: pip install Pillow")


def _premultiply(img):
    """Convert straight-alpha RGBA to premultiplied RGBA (for quality resize)."""
    px = list(img.getdata())
    pre = [(r * a // 255, g * a // 255, b * a // 255, a) for r, g, b, a in px]
    out = img.copy()
    out.putdata(pre)
    return out


def _unpremultiply(img):
    """Convert premultiplied RGBA back to straight alpha."""
    px = list(img.getdata())
    straight = []
    for r, g, b, a in px:
        if a > 0:
            straight.append((min(255, r * 255 // a), min(255, g * 255 // a), min(255, b * 255 // a), a))
        else:
            straight.append((0, 0, 0, 0))
    out = img.copy()
    out.putdata(straight)
    return out


def resize_png(src_bytes: bytes, max_w: int, max_h: int = None) -> bytes:
    """High-quality downscale using Lanczos on premultiplied alpha.

    If max_h is given, fit-within max_w × max_h (never upscale).
    Otherwise resize to exactly max_w wide, keeping aspect ratio.
    Result is stored as straight alpha so PvZ DrawImage works correctly.
    """
    Image = _get_pil()
    img = Image.open(io.BytesIO(src_bytes)).convert("RGBA")
    orig_w, orig_h = img.size
    if max_h is not None:
        scale = min(max_w / orig_w, max_h / orig_h, 1.0)
        target_w = max(1, round(orig_w * scale))
        target_h = max(1, round(orig_h * scale))
    else:
        target_w = max_w
        target_h = max(1, round(orig_h * max_w / orig_w))
    pre = _premultiply(img)
    pre_resized = pre.resize((target_w, target_h), Image.LANCZOS)
    result = _unpremultiply(pre_resized)
    buf = io.BytesIO()
    result.save(buf, format="PNG")
    return buf.getvalue()


def existing_order():
    if not os.path.exists(HEADER):
        return []
    with open(HEADER, encoding="utf-8") as f:
        return re.findall(r'\{ "([^"]+)", kModArt\d+, sizeof', f.read())


def main():
    # Collect source file names (minus .png)
    source_files = {n[:-4] for n in os.listdir(ART_DIR) if n.lower().endswith(".png")}

    # Build the list of (packed_name, bytes) entries
    # Start by collecting non-plant-art sources in sorted order
    plain_names = sorted(source_files - _SOURCE_NAMES)

    # For plant art sources, generate variant entries
    # Preserve existing order where possible, appending new names at the end
    old_order = existing_order()
    # Remove any old variant names that are now auto-generated
    old_plain = [n for n in old_order if n in plain_names]
    old_variants = [n for n in old_order if n in _VARIANT_NAMES]

    # Build ordered list of packed entries: (name, data_bytes)
    entries: list[tuple[str, bytes]] = []
    seen: set[str] = set()

    def add(name: str, data: bytes):
        if name not in seen:
            entries.append((name, data))
            seen.add(name)

    # 1. Plain images in old order first, then new ones
    for n in old_plain:
        with open(os.path.join(ART_DIR, n + ".png"), "rb") as f:
            add(n, f.read())
    for n in plain_names:
        if n not in seen:
            with open(os.path.join(ART_DIR, n + ".png"), "rb") as f:
                add(n, f.read())

    # 2. Plant art variants in old order first, then new ones
    for n in old_variants:
        # Find the source and target dimensions
        for base, variants in PLANT_ART_VARIANTS.items():
            for vtuple in variants:
                vname, vw = vtuple[0], vtuple[1]
                vh = vtuple[2] if len(vtuple) > 2 else None
                if vname == n:
                    src_path = os.path.join(ART_DIR, base + ".png")
                    if os.path.exists(src_path):
                        with open(src_path, "rb") as f:
                            src = f.read()
                        add(vname, resize_png(src, vw, vh))
                    break

    # Any variants not yet added
    for base, variants in PLANT_ART_VARIANTS.items():
        src_path = os.path.join(ART_DIR, base + ".png")
        if not os.path.exists(src_path):
            print(f"warning: {base}.png not found in mod-art/, skipping variants")
            continue
        with open(src_path, "rb") as f:
            src = f.read()
        if not src.startswith(PNG_MAGIC):
            sys.exit(f"{base}.png is not a PNG")
        for vtuple in variants:
            vname, vw = vtuple[0], vtuple[1]
            vh = vtuple[2] if len(vtuple) > 2 else None
            if vname not in seen:
                add(vname, resize_png(src, vw, vh))

    if not entries:
        sys.exit("no images to pack")

    # Validate all data is PNG
    for name, data in entries:
        if not data.startswith(PNG_MAGIC):
            sys.exit(f"{name}: packed data is not a valid PNG")

    out = [
        "// PvZ 1.5: art for the mod (mostly drawn by Bubba), packed into the exe as PNGs (see ModArt.cpp)",
        "// Generated by tools/pvz15/gen_modart.py from mod-art/*.png: edit the PNGs, then rerun it.",
        "#pragma once",
        "#include <cstddef>",
        "",
    ]
    for i, (name, data) in enumerate(entries):
        out.append("static const unsigned char kModArt%d[] = {" % i)
        for j in range(0, len(data), 24):
            out.append(",".join(str(b) for b in data[j:j + 24]) + ",")
        out.append("};")
        out.append("")
    out.append("struct ModArtFile { const char* mName; const unsigned char* mData; size_t mSize; };")
    out.append("static const ModArtFile kModArtFiles[] = {")
    for i, (name, _) in enumerate(entries):
        out.append('    { "%s", kModArt%d, sizeof(kModArt%d) },' % (name, i, i))
    out.append("};")
    with open(HEADER, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(out) + "\n")
    print("wrote %d pictures to %s" % (len(entries), os.path.relpath(HEADER, ROOT)))


if __name__ == "__main__":
    main()
