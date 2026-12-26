# Membuat atlas font (Roboto Medium) -> font.h
from PIL import Image, ImageFont, ImageDraw
import sys
SIZE = 40
f = ImageFont.truetype("/usr/share/fonts/truetype/google-fonts/ofl/roboto/Roboto[wdth,wght].ttf", SIZE)
try: f.set_variation_by_axes([600, 100])
except Exception as e: print("var", e)
asc, desc = f.getmetrics()
chars = [chr(c) for c in range(32, 127)]
W = 512; pad = 2
x = pad; y = pad; rowh = asc + desc + pad
glyphs = []
img = Image.new("L", (W, 512), 0)
d = ImageDraw.Draw(img)
for ch in chars:
    l, t, r, b = f.getbbox(ch)
    adv = f.getlength(ch)
    gw = max(0, r - l); gh = max(0, b - t)
    if x + gw + pad > W: x = pad; y += rowh
    if gw and gh: d.text((x - l, y - t), ch, font=f, fill=255)
    glyphs.append((ord(ch), x, y, gw, gh, l, t, adv))
    x += gw + pad
H = y + rowh
H2 = 1
while H2 < H: H2 *= 2
img = img.crop((0, 0, W, H2))
img.save("tools/atlas.png")
data = img.tobytes()
with open("font.h", "w") as o:
    o.write("// Dibuat otomatis oleh tools/genfont.py (Roboto, Apache 2.0)\n#pragma once\n")
    o.write(f"#define FONT_W {W}\n#define FONT_H {H2}\n#define FONT_PX {SIZE}\n#define FONT_ASC {asc}\n#define FONT_DESC {desc}\n")
    o.write("struct FontGlyph { short x, y, w, h, ox, oy; float adv; };\n")
    o.write("static const FontGlyph kGlyphs[95] = {\n")
    for (c, gx, gy, gw, gh, l, t, adv) in glyphs:
        o.write(f" {{{gx},{gy},{gw},{gh},{l},{t},{adv:.2f}f}},\n")
    o.write("};\n")
    # RLE: pasangan (jumlah, nilai) agar header kecil
    rle = []; i = 0
    while i < len(data):
        v = data[i]; n = 1
        while i + n < len(data) and data[i+n] == v and n < 255: n += 1
        rle += [n, v]; i += n
    o.write(f"#define FONT_RLE_LEN {len(rle)}\nstatic const unsigned char kFontRLE[] = {{\n")
    for k in range(0, len(rle), 32):
        o.write(",".join(str(v) for v in rle[k:k+32]) + ",\n")
    o.write("};\n")
print(W, H2, asc, desc, len(rle))
