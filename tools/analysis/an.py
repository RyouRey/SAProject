import struct,re,subprocess
F='/mnt/user-data/uploads/libGTASA.so'; d=open(F,'rb').read()
def off(v): return v if v<0x810e98 else v-0x10000
syms={};bya={}
S=0x25890;N=0x80748//24;ST=0xa5fd8;L=[]
for i in range(N):
    n,inf,o,shn,v,z=struct.unpack_from('<IBBHQQ',d,S+i*24)
    e=d.index(b'\0',ST+n); nm=d[ST+n:e].decode(); L.append((nm,v,z))
    if v: syms[nm]=(v,z); bya[v]=nm
rel={}
for b,z in((0x17c678,0x77628),(0x1f3ca0,0x251e8)):
    for i in range(z//24):
        a,inf,ad=struct.unpack_from('<QQq',d,b+i*24)
        s=inf>>32; rel[a]=L[s][0] if s else bya.get(ad,hex(ad))
