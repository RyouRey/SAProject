from scmdis import *
import ctypes, math, sys
import gen
L=ctypes.CDLL('./t.so'); L.frame.argtypes=[ctypes.c_void_p,ctypes.c_void_p,ctypes.c_float]
mainb=ctypes.create_string_buffer(main,len(main))
class M:
    def __init__(s,name,patched=True):
        s.o=gen.B[name][0]; s.b=ctypes.create_string_buffer(s.o,len(s.o)); s.v={}; s.p=patched; s.press=set(); s.t={}
    def get(s,a): return s.v.get(a,0) if isinstance(a,str) and a[0] in '$@' else (float(a[:-1]) if isinstance(a,str) else a)
    def run(s,pc,ends,fps,maxn=3000):
        b=bytes(s.b) if s.p else s.o; flag=True; st=[]
        for _ in range(maxn):
            if pc in ends and not st: return pc
            q,op,neg,nm,A=ins(b,pc); g=s.get; c=None; a0=A[0] if A else None
            if op==0: pass
            elif op==0xd6: conds=[]; mode=A[0]; s.m=(mode,conds)
            elif op==0x4d: 
                mode,co=s.m; f=all(co) if mode<8 else any(co)
                if not f: pc=abs(A[0]); continue
            elif op==2: pc=abs(A[0]); continue
            elif op==0x50: st.append(q); pc=abs(A[0]); continue
            elif op==0x51: 
                if not st: return pc
                pc=st.pop(); continue
            elif op in(4,5,6,7,0x84,0x85,0x86,0x87,0x88,0x89,0x8a,0x8b): s.v[a0]=g(A[1])
            elif op in(8,9,0xa,0xb,0x58,0x59,0x5a,0x5b,0x5c,0x5d,0x5e,0x5f): s.v[a0]=g(a0)+g(A[1])
            elif op in(0xc,0xd,0xe,0xf,0x60,0x61,0x62,0x63,0x64,0x65,0x66,0x67): s.v[a0]=g(a0)-g(A[1])
            elif op in(0x10,0x11,0x12,0x13,0x6b): s.v[a0]=g(a0)*g(A[1])
            elif op in(0x15,0x17): s.v[a0]=g(a0)/g(A[1])
            elif op in(0x8c,0x90,0x92,0x91): s.v[a0]=int(g(A[1]))
            elif op in(0x18,0x19,0x1a,0x1b,0x1c,0x1d,0x1e,0x1f,0x20,0x21,0x22,0x23,0x24,0x25,0x26,0x27): c=g(A[0])>g(A[1])
            elif 0x28<=op<=0x37: c=g(A[0])>=g(A[1])
            elif op in(0x38,0x39,0x42,0x43,0x4a4,0x3a,0x3b,0x3c): c=g(A[0])==g(A[1])
            elif op==0xa51: c=A[0] in s.press
            elif op==0x118: c=False
            elif op==0x112: c=False
            elif op==0x109: s.v['skor']=s.v.get('skor',0)+1
            elif op==0x10b: s.v[A[1]]=10**6
            elif op in(0xe1,0xa52,0xa54): c=False
            elif op in(0x9f1,0x97b,0x605,0x614,0x393,0x1bd,0x3e6,0x6e): pass
            elif op==0x611: c=False
            elif op in(0x652,0x653): s.v[A[1]]=1000.
            elif op==0x62e: s.v[A[2]]=1
            else: raise Exception('op %04x %s di %x'%(op,nm,pc))
            if c is not None: s.m[1].append(bool(c)!=bool(neg))
            pc=q
        raise Exception('tak selesai')
    def tick(s,fps):
        L.frame(ctypes.addressof(s.b),ctypes.addressof(mainb),fps)
def each(name,f):
    r=[]
    for p,fps in((True,30),(True,60),(True,90),(True,120),(False,30),(False,60),(False,120)): r.append(f(M(name,p),fps))
    return r
def loop(m,fps,sec,fn):
    for i in range(int(round(sec*fps))): m.tick(fps); fn(i)
def show_(t,r): print('%-38s baru 30/60/90/120: %s | asli 30/60/120: %s'%(t,' '.join(map(str,r[:4])),' '.join(map(str,r[4:]))))
def noise(n,a,v):
    def f(m,fps): m.v[v]=100.; loop(m,fps,1,lambda i:m.run(a,{a+10},fps)); return round(m.v[v],1)
    return f
show_('Home Invasion: meter sesudah 1 dtk',each('GUNS1',noise('GUNS1',0x4398,'@175')))
show_('Bongkar rumah: meter sesudah 1 dtk',each('BURGJB',noise('BURGJB',0x1a60,'@49')))
def crate(m,fps):
    m.v['@132']=5; m.press={1}; n=[0]
    def go(i):
        if m.v.get('$32964',0)<100: m.run(0x2b4f,{0x2bb2},fps); n[0]=i+1
    loop(m,fps,3,go); return round(n[0]/fps,2)
show_('Catalyst: detik sampai tenaga penuh',each('RYDER3',crate))
def bet(a,e,w,pre={}):
    def f(m,fps):
        m.press={w}; m.v.update(pre)
        def go(i): m.v['@40']=int(1000*i/fps) if not m.v.get('_r') else m.v['@40']; T(m,i,fps); m.run(a,e,fps)
        def T(m,i,fps):
            # TIMERA: @40 bertambah tiap frame, disetel 0 oleh skrip
            m.v['@40']=m.t.get('t',0)+1000/fps; m.t['t']=m.v['@40']
        def go2(i):
            m.v['@40']=m.v.get('@40',0)+1000/fps; m.run(a,e,fps)
        loop(m,fps,2.5,go2); return m.v.get('skor',0)
    return f
for n,a,w,e,pre in (('BLACKJ',0x20d3,62,0x2298-4,{}),('WOF',0x1519,62,0x196c,{}),('POOL2',0x1257,62,0x13ff,{'@165':10**6,'$43272':10**6}),('LOWR',0x2afb,62,0x2ca3,{}),('SWEET6',0x478b,62,0x4933,{}),
                 ('BLACKJ',0x2294,63,0x23ef,{'$42196':10**6}),('WOF',0x1766,63,0x1953,{}),('POOL2',0x1418,63,0x155a,{'@164':10**6}),('LOWR',0x2cbc,63,0x2e0f,{}),('SWEET6',0x494c,63,0x4a9f,{})):
    ex=set(x[0] for x in dis(gen.B[n][0],e,e+400))
    try: show_('%s tombol %d: langkah dlm 2,5 dtk'%(n,w),each(n,bet(a,ex|{e},w,pre)))
    except Exception as E: print(n,w,'!',E)
def gym(n,a,e):
    def f(m,fps):
        m.v.update({'$12796':1,'$12828':1.0,'$12824':0.0}); c=[None]
        def go(i):
            m.run(a,{e},fps)
            if c[0] is None and m.v['$12824']>=.9: c[0]=(i+1)/fps
        loop(m,fps,2,go); return round(c[0],2)
    return f
show_('Bench press: detik mengejar 90%',each('GYMBENC',gym('GYMBENC',0x192a,0x197a))); show_('Dumbbell: detik mengejar 90%',each('GYMDUMB',gym('GYMDUMB',0x183a,0x188a)))
def para(m,fps):
    m.v.update({'$11548':-10.,'$11580':-30.,'@1':0.,'@2':0.}); 
    def go(i): m.run(0xfe6,{0x1008},fps); m.v['@21']=30.-m.v['@2']; m.run(0xca0,{0xccc},fps)
    loop(m,fps,1,go); return (round(m.v['$11580'],2),round(m.v['@1'],1))
show_('Parasut: kecepatan turun, arah',each('PLCHUTE',para))
def spin(m,fps): m.v['@263']=100.; loop(m,fps,1,lambda i:m.run(0x5e07,{0x5e11},fps)); return round(m.v['@263'],1)
show_('Biliar: putaran bola putih',each('POOL2',spin))
def cue(m,fps): m.v.update({'@254':.2,'@255':0.}); loop(m,fps,.1,lambda i:m.run(0x3dcc,set(),fps)); return round(m.v['@255'],3)
show_('Biliar: tongkat mundur 0,1 dtk',each('POOL2',cue))
def boat(m,fps):
    m.v.update({'$38240':3,'$38244':255}); c=[0]
    def go(i):
        m.run(0x5cda,{0x5d81},fps)
        if m.v['$38244']>0: c[0]=(i+1)/fps
    loop(m,fps,3,go); return round(c[0],2)
show_('Sekolah kapal: detik layar terang',each('BOAT',boat))
# Quadruple
mm=M.__new__(M); mm.o=bytes(mainb); mm.b=mainb; mm.p=True; mm.v={}; mm.press=set()
conv=lambda h: (mm.v.update({'$5264':int(h),'$5312':h-int(h),'$5272':0}),mm.run(0x2a58c,{0x2a5a8},30),mm.v['$5272'])[2]
print('Quadruple tinggi 3.9/4.0/11:',conv(3.9),conv(4.0),conv(11.2),'| asli:',end=' '); mm.p=False; mm.o=main; print(conv(3.9),conv(4.0),conv(11.2))
