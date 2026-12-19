# Membuat atlas font dan logo dalam bentuk array C.
from PIL import Image, ImageFont, ImageDraw, ImageFilter
import sys, zlib
T='/home/claude/ui/ttf/'
FONTS=[('kTitle','michroma-latin-400-normal.ttf',48),('kBody','inter-latin-600-normal.ttf',40),('kBodyBold','inter-latin-700-normal.ttf',40),
       ('kGta','pricedown.ttf',56),('kScript','diploma.ttf',56)] # Pricedown & Diploma: font GTA SA dari pengguna
CH=[chr(c) for c in range(32,127)]+list('ÀÁÂÄÇÈÉÊËÌÍÎÏÑÒÓÔÖÙÚÛÜßàáâäçèéêëìíîïñòóôöùúûü¡¿•‹›')
AW=1024; pad=3
atlas=Image.new('L',(AW,2048),0); x=y=0; rowh=0
out=[]
for name,f,size in FONTS:
    ft=ImageFont.truetype(T+f,size); asc,desc=ft.getmetrics()
    glyphs=[]
    for ch in CH:
        l,t,r,b=ft.getbbox(ch); adv=ft.getlength(ch)
        w,h=max(r-l,0),max(b-t,0)
        if x+w+pad>AW: x=0; y+=rowh+pad; rowh=0
        if w and h:
            im=Image.new('L',(w,h),0); ImageDraw.Draw(im).text((-l,-t),ch,font=ft,fill=255); atlas.paste(im,(x,y))
        glyphs.append((ord(ch),x,y,w,h,l,t,adv)); x+=w+pad; rowh=max(rowh,h)
    x=0; y+=rowh+pad; rowh=0
    out.append((name,size,asc,desc,glyphs))
assert y<2048, y
used=y
atlas=atlas.crop((0,0,AW,((used+3)//4)*4))
def carr(name,data):
    return 'static const unsigned char %s[%d] = {\n%s\n};\n'%(name,len(data),',\n'.join(','.join(str(b) for b in data[i:i+40]) for i in range(0,len(data),40)))
with open('../ModernUI/src/fonts.inc','w') as o:
    o.write('// Dibuat oleh tools/assets.py: Michroma, Inter (OFL), Pricedown, Diploma (dari pengguna)\n')
    z=zlib.compress(atlas.tobytes(),9)
    o.write('static const int kAtlasW = %d, kAtlasH = %d;\n'%atlas.size)
    o.write(carr('kAtlasZ',z))
    for name,size,asc,desc,g in out:
        o.write('static const Glyph %sGlyphs[] = {\n'%name)
        for c,gx,gy,w,h,l,t,adv in g: o.write('    {%d,%d,%d,%d,%d,%d,%d,%.2ff},\n'%(c,gx,gy,w,h,l,t,adv))
        o.write('};\nstatic const FontData %s = {%d, %d, %d, %d, %sGlyphs};\n'%(name,size,asc,desc,len(g),name))
print('atlas',atlas.size,'zlib',len(z))
# logo: buang latar putih dengan isi dari tepi
im=Image.open(sys.argv[1]).convert('RGBA'); W,H=im.size
from collections import deque
px=im.load(); seen=bytearray(W*H); q=deque()
for xx in range(W): q.extend([(xx,0),(xx,H-1)])
for yy in range(H): q.extend([(0,yy),(W-1,yy)])
while q:
    a,b=q.popleft()
    if a<0 or b<0 or a>=W or b>=H or seen[b*W+a]: continue
    r,g,bb,_=px[a,b]
    if r<200 or g<200 or bb<200: continue
    seen[b*W+a]=1; px[a,b]=(0,0,0,0); q.extend([(a+1,b),(a-1,b),(a,b+1),(a,b-1)])
# tepi halus: piksel terang yang menempel ke luar jadi setengah tembus
bbox=im.getbbox(); im=im.crop(bbox)
lw=900; lh=round(im.size[1]*lw/im.size[0]); im=im.resize((lw,lh),Image.LANCZOS)
# warna di bagian tembus = hitam supaya tidak ada pinggiran putih saat difilter
bg=Image.new('RGBA',im.size,(0,0,0,0)); 
data=bytearray(im.tobytes())
for i in range(0,len(data),4):
    if data[i+3]==0: data[i]=data[i+1]=data[i+2]=0
im=Image.frombytes('RGBA',im.size,bytes(data)); im.save('/tmp/logo_cut.png')
z=zlib.compress(bytes(data),9)
with open('../ModernUI/src/logo.inc','w') as o:
    o.write('// Logo dari pengguna, latar dibuang oleh tools/assets.py\n')
    o.write('static const int kLogoW = %d, kLogoH = %d;\n'%im.size); o.write(carr('kLogoZ',z))
print('logo',im.size,'zlib',len(z))
