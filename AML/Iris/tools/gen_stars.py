#!/usr/bin/env python3
# gen_stars.py - Yale Bright Star Catalog (bsc5-all.json, J2000) -> jni/math/stars_data.cpp
# Pemakaian: python3 tools/gen_stars.py bsc5-all.json jni/math/stars_data.cpp
# Sumber: https://github.com/brettonw/YaleBrightStarCatalog (MIT; data BSC5 domain publik)
# Isi per bintang: vektor satuan ekuator J2000 (x ke titik Aries, z ke kutub utara langit) x 32767,
# magnitudo V x 100, suhu warna (K) dari B-V (Ballesteros 2012) bila K katalog tidak ada.
import json, math, sys
src, dst = sys.argv[1], sys.argv[2]
stars = []
for s in json.load(open(src)):
    try:
        v = float(s['Vmag'])
        ra = (int(s['RAh']) + int(s['RAm']) / 60 + float(s['RAs']) / 3600) * 15.0
        de = (int(s['DEd']) + int(s['DEm']) / 60 + float(s['DEs']) / 3600) * (-1 if s['DE-'] == '-' else 1)
    except (KeyError, ValueError):
        continue
    k = None
    if s.get('K'):
        try: k = float(s['K'])
        except ValueError: k = None
    if k is None and s.get('B-V'):
        try:
            bv = float(s['B-V']); k = 4600 * (1 / (0.92 * bv + 1.7) + 1 / (0.92 * bv + 0.62))
        except ValueError: k = None
    if k is None: k = 6000
    k = max(2000, min(30000, k))
    r, d = math.radians(ra), math.radians(de)
    x, y, z = math.cos(d) * math.cos(r), math.cos(d) * math.sin(r), math.sin(d)
    stars.append((round(x * 32767), round(y * 32767), round(z * 32767), round(v * 100), round(k)))
stars.sort(key=lambda t: t[3])            # terang dulu: batas magnitudo = jumlah awal larik
with open(dst, 'w') as f:
    f.write('// stars_data.cpp - dibuat oleh tools/gen_stars.py dari Yale Bright Star Catalog (BSC5, J2000). Jangan diedit.\n')
    f.write('// Sumber JSON: github.com/brettonw/YaleBrightStarCatalog (MIT). Data BSC5: domain publik.\n')
    f.write('#include "math/skyobj.h"\n\nnamespace iris::skyobj {\n\n')
    f.write('const int kStarCount = %d;\n' % len(stars))
    f.write('const StarRec kStars[%d] = {\n' % len(stars))
    for i in range(0, len(stars), 4):
        f.write('    ' + ' '.join('{%d,%d,%d,%d,%d},' % t for t in stars[i:i + 4]) + '\n')
    f.write('};\n\n} // namespace iris::skyobj\n')
print(len(stars), 'bintang; paling terang', stars[0][3] / 100, 'paling redup', stars[-1][3] / 100)
