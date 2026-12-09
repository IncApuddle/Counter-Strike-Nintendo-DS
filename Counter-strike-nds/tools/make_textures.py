#!/usr/bin/env python3
"""Ready textures ("CSTX") for the images of the game (guns, shop, map select,
UI sprites, player skins...).

The game used to embed BMP files: each time one was loaded (for example when
switching guns), the BMP was converted in RAM (2 buffers allocated with calloc,
the rows flipped, the palette converted). A CSTX file is already in the format
of the DS: it is copied to VRAM as it is, nothing is allocated.

    python3 tools/make_textures.py            # convert all the images
    python3 tools/make_textures.py ak47 awp   # only these images

The editable images are in tools/textures/<name>.bmp (BMP, 4 or 8 bpp with a
palette, color 0 = transparent). The first run copies there the BMP files that
were in data/. To change an image: edit tools/textures/<name>.bmp, run this
script, rebuild the game. To add a new image: put the BMP in tools/textures/,
run the script, data/<name>.bin is created.

If an image only uses the 16 first colors of its palette it is saved as a 16
colors texture (NE_PAL16, half of the VRAM), otherwise as 256 colors.

data/text_bmp.bin (the font) stays a BMP: tools/make_font.py writes it.

Format (little endian):
    char magic[4] = "CSTX"
    u16 width, height   real size of the image
    u16 texwidth        width in VRAM (power of 2, >= 8, >= width)
    u16 bpp             4 or 8
    u16 ncolors         palette entries (16 or 256)
    u16 stride          bytes per row in this file (even)
    u16 palette[ncolors]        RGB15
    pixels: height rows, top row first, stride bytes per row
            (4 bpp: 2 pixels per byte, the left pixel in the low 4 bits)
    The rows are not padded to texwidth here (less RAM): the game pads them
    when it copies them to VRAM.
"""
import os
import shutil
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.path.join(ROOT, "data")
# Big images shown only some times (guns, shop, map selection, hostage):
# nitrofs/data, loaded from the file when they are shown (see
# source/engine/cs_files.h). The others stay in data/ (always in the RAM).
NITRO_DATA = os.path.join(ROOT, "nitrofs", "data")
NITRO_PREFIXES = ("tex_map_image_",)
NITRO_NAMES = {
    "knifect", "glock18", "uspsilencer", "p228", "deagle", "elite", "fivesevent",
    "m3super90", "xm1014", "m249", "mac10", "tmp", "mp5", "ump45", "p90", "famas",
    "galil", "ak47", "scout", "m4a1", "aug", "sg552", "sg550", "awp", "g3sg1",
    "fraggrenade", "smokegrenade", "flashthrowed", "c4", "defuser", "kevlar",
    "kevlar_helmet", "tex_Hostage",
}


def output_path(name):
    if name in NITRO_NAMES or name.startswith(NITRO_PREFIXES):
        os.makedirs(NITRO_DATA, exist_ok=True)
        return os.path.join(NITRO_DATA, name + ".bin")
    return os.path.join(DATA, name + ".bin")
SRC = os.path.join(ROOT, "tools", "textures")
SKIP = {"text_bmp"}  # Made by tools/make_font.py (it patches the BMP)


def read_bmp(raw, name):
    if raw[:2] != b"BM":
        raise ValueError(f"{name}: not a BMP file")
    offset = struct.unpack_from("<I", raw, 10)[0]
    hsize, w, h, planes, bits, comp = struct.unpack_from("<IiiHHI", raw, 14)
    ncolors = struct.unpack_from("<I", raw, 46)[0]
    if comp != 0 or bits not in (4, 8):
        raise ValueError(f"{name}: only uncompressed 4 or 8 bpp BMP files")
    top_down = h < 0
    h = abs(h)
    maxcolors = 1 << bits
    if ncolors == 0 or ncolors > maxcolors:
        ncolors = maxcolors

    # Same conversion as CS_TexturePrepareBMP(): missing colors are black
    pal_at = 14 + hsize
    palette = []
    for i in range(maxcolors):
        if i < ncolors:
            b, g, r = raw[pal_at + i * 4: pal_at + i * 4 + 3]
            palette.append((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10))
        else:
            palette.append(0)

    stride = ((w * bits + 31) // 32) * 4
    pixels = []
    for y in range(h):
        srcy = y if top_down else h - 1 - y
        row = raw[offset + srcy * stride: offset + srcy * stride + stride]
        if bits == 8:
            pixels.append(list(row[:w]))
        else:
            line = []
            for x in range(w):
                v = row[x >> 1]
                line.append((v >> 4) if (x & 1) == 0 else (v & 15))
            pixels.append(line)
    return w, h, palette, pixels


def make_cstx(w, h, palette, pixels):
    texwidth = 8
    while texwidth < w:
        texwidth <<= 1
    used = max(max(row) for row in pixels)
    if used < 16:
        bpp, palette = 4, palette[:16]
    else:
        bpp = 8
        palette = (palette + [0] * 256)[:256]

    if bpp == 8:
        stride = (w + 1) & ~1
    else:
        stride = (((w + 1) // 2) + 1) & ~1
    out = bytearray(b"CSTX")
    out += struct.pack("<6H", w, h, texwidth, bpp, len(palette), stride)
    out += struct.pack(f"<{len(palette)}H", *palette)
    for row in pixels:
        if bpp == 8:
            row = row + [0] * (stride - w)
            out += bytes(row)
        else:
            row = row + [0] * (stride * 2 - w)
            out += bytes(row[x] | (row[x + 1] << 4) for x in range(0, stride * 2, 2))
    while len(out) % 4:
        out += b"\0"
    return bytes(out), bpp, texwidth


def main():
    os.makedirs(SRC, exist_ok=True)

    # First run: keep the BMP files of data/ as the editable images
    for f in sorted(os.listdir(DATA)):
        name, ext = os.path.splitext(f)
        if ext != ".bin" or name in SKIP:
            continue
        path = os.path.join(DATA, f)
        with open(path, "rb") as fp:
            is_bmp = fp.read(2) == b"BM"
        dst = os.path.join(SRC, name + ".bmp")
        if is_bmp and not os.path.exists(dst):
            shutil.copyfile(path, dst)

    names = sorted(os.path.splitext(f)[0] for f in os.listdir(SRC)
                   if f.lower().endswith(".bmp"))
    names = [n for n in names if n not in SKIP]
    if len(sys.argv) > 1:
        names = [n for n in names if n in sys.argv[1:]]

    before = after = 0
    for name in names:
        src = os.path.join(SRC, name + ".bmp")
        raw = open(src, "rb").read()
        w, h, palette, pixels = read_bmp(raw, name)
        data, bpp, texwidth = make_cstx(w, h, palette, pixels)
        open(output_path(name), "wb").write(data)
        before += len(raw)
        after += len(data)
        print(f"{name:26s} {w:3d}x{h:<3d} -> {texwidth:3d}x{h:<3d} "
              f"{16 if bpp == 4 else 256:3d} colors  {len(raw):6d} -> {len(data):6d} bytes")
    print(f"{len(names)} images: {before} -> {after} bytes")


if __name__ == "__main__":
    main()
