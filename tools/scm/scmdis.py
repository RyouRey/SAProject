# Pembongkar skrip GTA SA Android 2.10. Set SCM_LIB = folder sannybuilder/library, SCM_DATA = folder mainV1.scm & scriptv1.img
import json,os,struct,sys
D={}
for f in('sa/sa.json','sa_mobile/sa_mobile.json'):
    for e in json.load(open(os.path.join(os.environ['SCM_LIB'],f)))['extensions']:
        for c in e['commands']: 
            if c.get('attrs',{}).get('is_unsupported') and int(c['id'],16) in D: continue
            D[int(c['id'],16)]=(c['name'],c['num_params'],c)
M=os.environ['SCM_DATA']+'/'
main=open(M+'mainV1.scm','rb').read(); img=open(M+'scriptv1.img','rb').read()
def arg(b,p):
    t=b[p]; p+=1
    if t==0: return None,p
    if t==1: return struct.unpack('<i',b[p:p+4])[0],p+4
    if t==2: return '$%d'%struct.unpack('<H',b[p:p+2])[0],p+2
    if t==3: return '@%d'%struct.unpack('<H',b[p:p+2])[0],p+2
    if t==4: return struct.unpack('<b',b[p:p+1])[0],p+1
    if t==5: return struct.unpack('<h',b[p:p+2])[0],p+2
    if t==6: return repr(round(struct.unpack('<f',b[p:p+4])[0],5))+'f',p+4
    if t in(7,8,0xC,0xD,0x12,0x13): 
        o,i,s,f=struct.unpack('<HHBB',b[p:p+6]); return '%s%d[%s%d,%d,%x]'%('$' if t in(7,12,18) else '@',o,'$' if f&0x80 else '@',i,s,f),p+6
    if t==9: return "'"+b[p:p+8].split(b'\0')[0].decode('latin1')+"'",p+8
    if t in(0xA,0x10): return 's$%d'%struct.unpack('<H',b[p:p+2])[0],p+2
    if t in(0xB,0x11): return 's@%d'%struct.unpack('<H',b[p:p+2])[0],p+2
    if t==0xE: n=b[p]; return '"'+b[p+1:p+1+n].decode('latin1')+'"',p+1+n
    if t==0xF: return "''"+b[p:p+16].split(b'\0')[0].decode('latin1')+"''",p+16
    if 0x20<=t<0x7f: return "r'"+b[p-1:p+127].split(b'\0')[0].decode('latin1')+"'",p+127
    raise ValueError('tipe %x di %x'%(t,p-1))
def ins(b,p):
    s=p; op=struct.unpack('<H',b[p:p+2])[0]; p+=2; neg=op&0x8000; op&=0x7fff
    if op not in D: raise ValueError('opcode %04x di %x'%(op,s))
    nm,n,c=D[op]; A=[]
    if op in(0x5B6,): return p+128,op,neg,nm,[b[p:p+128]]
    if op in (0x4f,0x913): n=-1
    if n<0:
        fix=len([x for x in c.get('input',[]) if x['type']!='arguments'])
        while True:
            a,p=arg(b,p)
            if a is None: break
            A.append(a)
    else:
        for _ in range(n):
            a,p=arg(b,p); A.append(a)
    return p,op,neg,nm,A
def dis(b,p,end,base=0,out=None):
    L=[]
    while p<end:
        try: q,op,neg,nm,A=ins(b,p)
        except (ValueError,struct.error,IndexError) as e: L.append((p,None,0,'!! '+str(e),[],p)); break
        L.append((p,op,neg,nm,A,q)); p=q
    return L
def show(L,base):
    r=[]
    for p,op,neg,nm,A,q in L:
        if op is None: r.append('%06x %s'%(p-base,nm)); continue
        A2=[('L%x'%-a if a<0 else 'M%x'%a) if op in(2,0x4d,0x4c,0x50,0x4f) and k==0 and isinstance(a,int) else str(a) for k,a in enumerate(A)]
        r.append('%06x %04x %s%s %s'%(p-base,op,'NOT ' if neg else '',nm,' '.join(A2)))
    return r
# kepala main.scm
def segs():
    p=0; S=[]
    for _ in range(7):
        n=struct.unpack('<i',main[p+3:p+7])[0]; S.append((p+7,n)); p=n
    return S
def missions():
    s=segs()[2][0]-7; # segmen misi
    p=s+8
    return p
if __name__=='__main__':
    S=segs(); print([(hex(a),hex(b)) for a,b in S]); 
    p=S[1][1]; print(main[p:p+32].hex(' '))
