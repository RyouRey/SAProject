#!/usr/bin/env python3
# Menanam semua shader di shader/ ke jni/core/shader_embedded.cpp (dipanggil build.sh kalau python3 ada; jalankan
# ulang setelah mengubah file .glsl/.fragment/.vertex). Shader ada di dalam libIrisDX.so, tidak ada folder di HP.
import os, sys, hashlib
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
src = os.path.join(root, 'shader')
out = os.path.join(root, 'jni', 'core', 'shader_embedded.cpp')
exts = ('.glsl', '.fragment', '.vertex')
names = sorted(n for n in os.listdir(src) if n.endswith(exts))
h = hashlib.sha1()
items = []
for n in names:
    t = open(os.path.join(src, n), 'rb').read()
    if t.startswith(b'\xef\xbb\xbf'): t = t[3:]
    t = t.replace(b'\r', b'').decode('utf-8')
    h.update(n.encode() + b'\0' + t.encode('utf-8') + b'\0')
    items.append((n, t))

def lit(t):
    # literal C biasa, dipecah per baris supaya mudah dibaca
    parts = []
    for line in t.split('\n'):
        s = line.replace('\\', '\\\\').replace('"', '\\"').replace('\t', '\\t')
        s = ''.join(c if 32 <= ord(c) < 127 else ''.join('\\%03o' % b for b in c.encode('utf-8')) for c in s)
        parts.append('"' + s + '\\n"')
    if t.endswith('\n'): parts = parts[:-1]
    return '\n    '.join(parts) if parts else '""'

w = ['// DIBUAT OTOMATIS oleh tools/embed_shaders.py dari shader/ - jangan diedit; edit shader/ lalu build ulang.',
     '#include "core/shader.h"', '', 'namespace iris::shader {', '']
for i, (n, t) in enumerate(items):
    w.append('// ---- %s' % n)
    w.append('static const char kSrc%d[] =\n    %s;' % (i, lit(t)))
w.append('')
w.append('static const EmbeddedShader kList[] = {')
for i, (n, t) in enumerate(items):
    w.append('    { "%s", kSrc%d, (unsigned)sizeof(kSrc%d) - 1 },' % (n, i, i))
w.append('};')
w.append('')
w.append('int EmbeddedCount() { return (int)(sizeof(kList) / sizeof(kList[0])); }')
w.append('const EmbeddedShader* EmbeddedAt(int i) { return i >= 0 && i < EmbeddedCount() ? &kList[i] : nullptr; }')
w.append('const char* EmbeddedHash() { return "%s"; }' % h.hexdigest()[:12])
w.append('')
w.append('} // namespace iris::shader')
text = '\n'.join(w) + '\n'
old = open(out).read() if os.path.exists(out) else None
if old != text: open(out, 'w').write(text)
sys.stderr.write('shader tertanam: %d file, hash %s -> %s%s\n' % (len(items), h.hexdigest()[:12], os.path.relpath(out, root),
                 '' if old != text else ' (tidak berubah)'))

# ---- database material bawaan: data/materials.dat -> jni/feature/material_dat.cpp (dipakai kalau file tidak ada di HP)
dat = os.path.join(root, 'data', 'materials.dat')
dout = os.path.join(root, 'jni', 'feature', 'material_dat.cpp')
t = open(dat, 'rb').read().replace(b'\r', b'').decode('utf-8')
text = ('// DIBUAT OTOMATIS oleh tools/embed_shaders.py dari data/materials.dat - jangan diedit.\n'
        '// (tanpa #include: kode yang dibangkitkan tidak bergantung header)\nnamespace iris::material {\n\nextern const char kDefaultDat[];\nconst char kDefaultDat[] =\n    ' + lit(t) + ';\n\n'
        '} // namespace iris::material\n')
old = open(dout).read() if os.path.exists(dout) else None
if old != text: open(dout, 'w').write(text)
sys.stderr.write('materials.dat bawaan -> %s%s\n' % (os.path.relpath(dout, root), '' if old != text else ' (tidak berubah)'))
