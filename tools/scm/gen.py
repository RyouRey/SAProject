from scmdis import *
import re
p0=0xe4f0+8; msz=struct.unpack('<I',main[p0:p0+4])[0]; nm=struct.unpack('<I',main[p0+8:p0+12])[0]&0xffff
off=list(struct.unpack('<%dI'%nm,main[p0+16:p0+16+4*nm])); B={}
for i,o in enumerate(off):
    e=off[i+1] if i+1<len(off) else len(main); b=main[o:e]
    if b[:3]==b'\xa4\x03\x09': B.setdefault(b[3:11].split(b'\0')[0].decode(),[]).append(b)
n=struct.unpack('<I',img[4:8])[0]
for i in range(n):
    o,s,_,x=struct.unpack('<IHH24s',img[8+i*32:40+i*32]); b=img[o*2048:(o+s)*2048]
    if b[:3]==b'\xa4\x03\x09': B.setdefault(b[3:11].split(b'\0')[0].decode(),[]).append(b)
f=lambda x:struct.pack('<f',x)
T=[] # (skrip, judul, [(off,tipe,imm,orig,alt,c)])
def one(s): assert len(B[s])==1,s; return B[s][0]
def imm(s,o,ty,c,pre=6,width=4):
    b=one(s); assert b[o+pre-1]==(6 if width==4 else 4),(s,hex(o),b[o:o+10].hex())
    if width==4: assert b[o+pre:o+pre+4]==f(c),(s,hex(o),b[o:o+10].hex())
    else: assert b[o+pre]==c
    return (o,ty,pre,b[o:o+pre+width],b'',c)
def alt(s,o,ln,op,new): b=one(s); assert b[o:o+2]==op,(s,hex(o),b[o:o+8].hex()); a=b[o:o+ln]; w=new(a); assert len(w)==ln; return (o,'ALT',0,a,w,0)
nop=lambda a:bytes(len(a))
zero=lambda a:a[:-1]+b'\0'
def bet(s,o): return alt(s,o,7,b'\x39\x80',lambda a:(chk(a),b'\x1b\x00\x04\x01'+a[2:5])[1])
def chk(a): assert a[2]==3 and a[5:7]==b'\x04\x01',a.hex()
def fix(s,o,ln,op,new): x=alt(s,o,ln,op,new); return (o,'FIX')+x[2:]
give=lambda s,o,ln:fix(s,o,ln,b'\xb2\x01',lambda a:(1/(a[-2:]==b'\x04\x00'),a[:-1]+b'\1')[1])
dec=lambda s,o,op:alt(s,o,7,op,zero)
G=[('POOL2',[imm('POOL2',o,'POW',.9) for o in(0x5d5a,0x5d64,0x5d6e)]+[imm('POOL2',o,'POW',.98) for o in(0x5e07,0x5e11)]+
     [imm('POOL2',0x3c19,'EDIV',20.),imm('POOL2',0x3c40,'LIN',.01),imm('POOL2',0x3dfb,'EDIV',3.),imm('POOL2',0x3e09,'LIN',.01,3),imm('POOL2',0x3e13,'LIN',-.01),
      imm('POOL2',0x3e39,'LIN',.01),imm('POOL2',0x3e4a,'LIN',-.01),bet('POOL2',0x126a),bet('POOL2',0x142b)]),
 ('BLACKJ',[bet('BLACKJ',0x20e6),bet('BLACKJ',0x22a7)]),('WOF',[bet('WOF',0x152c),bet('WOF',0x1779)]),
 ('LOWR',[bet('LOWR',0x2b0e),bet('LOWR',0x2ccf)]),('SWEET6',[bet('SWEET6',0x479e),bet('SWEET6',0x495f)]),
 ('ROULETE',[fix('ROULETE',o,7,b'\x06\0',lambda a:(1/(a[-1]==80),a[:-1]+b'\x60')[1]) for o in(0x2279,0x2479)]),
 ('GUNS1',[imm('GUNS1',0x4398,'POW',.99)]),('BURGJB',[imm('BURGJB',0x1a60,'POW',.99)]),
 ('RYDER3',[alt('RYDER3',0x2b6a,8,b'\x5e\0',nop)]),
 ('GYMBENC',[imm('GYMBENC',0x697,'FRM',20,6,1),alt('GYMBENC',0x1963,8,b'\x86\0',nop),alt('GYMBENC',0x1972,8,b'\x59\0',nop)]),
 ('GYMDUMB',[imm('GYMDUMB',0x7aa,'FRM',20,6,1),alt('GYMDUMB',0x1873,8,b'\x86\0',nop),alt('GYMDUMB',0x1882,8,b'\x59\0',nop)]),
 ('GYMBIKE',[imm('GYMBIKE',0x800,'FRM',20,6,1)]),('GYMTREA',[imm('GYMTREA',0x63d,'FRM',20,6,1)]),
 ('PLCHUTE',[imm('PLCHUTE',o,'EDIV',20.) for o in(0x3da,0x45e,0xca0,0xd8a,0xec3,0xf62,0xff6)]+[imm('PLCHUTE',0x3f4,'DIVK',5.),imm('PLCHUTE',0xcba,'DIVK',15.)]+[imm('PLCHUTE',o,'EMUL',.01) for o in(0x5db,0x605)]),
 ('DSKOOL',[dec('DSKOOL',0x67ed,b'\x0a\0'),dec('DSKOOL',0x6841,b'\x0e\0')]),('BSKOOL',[dec('BSKOOL',0x316e,b'\x0a\0'),dec('BSKOOL',0x31c2,b'\x0e\0')]),
 ('BOAT',[dec('BOAT',0x5cff,b'\x08\0'),dec('BOAT',0x5d53,b'\x0c\0')]),
 ('CASINO6',[give('CASINO6',0x17fe,0),give('CASINO6',0x18c8,0)] if 0 else None),]
def ln(s,o): b=one(s); return ins(b,o)[0]-o
g=lambda s,*o:(s,[give(s,x,ln(s,x)) for x in o])
G=[x for x in G if x[1]]+[g('CASINO6',0x17fe,0x18c8),g('HEIST3',0x450a),g('MANSIO2',0x2034),g('BURGLAR',0xefb),g('GFDATE',0x4062)]
h=0x2a590; q=main[h:h+10]; assert q==b'\x20\0\x02\xc0\x14\x06'+f(4.),q.hex()
idx=struct.pack('<H',5264)
hj=(h,'FIX',0,q,b'\x18\0\x02'+idx+b'\x05\x03\0'+b'\0\0',0)
C=['// Dibuat skrip gen.py dari skrip asli Android 2.10 (mainV1.scm, scriptv1.img). Jangan diubah tangan.','static const ScItem kScItems[] = {']
grp=[];k=0; by=lambda b:'{'+','.join('0x%02X'%x for x in b)+'}' if b else '{0}'
for s,it in G+[('',[hj])]:
    grp.append((s,k,len(it))); k+=len(it)
    for o,ty,pre,a,w,c in it: assert len(a)<=20,(s,hex(o),len(a)); C.append('    {0x%X, SC_%s, %d, %d, %s, %s, %sf},'%(o,ty,pre,len(a),by(a),by(w),repr(float(c))))
C.append('};'); C.append('static const struct { char name[8]; uint8_t from, n; } kScGroups[] = {')
C+=['    {"%s", %d, %d},'%x for x in grp]; C.append('};')
open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'../../In-App/LimitAdjustment/src/fix/script_fix.inc'),'w').write('\n'.join(C)+'\n'); print(k,'titik',len(grp),'skrip')
