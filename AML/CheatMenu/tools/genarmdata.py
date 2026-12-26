# Membuat armdata.h dari file data ARM CheatMenu (missions.dat, cutscenes.dat, animations.dat).
# Pakai: python3 tools/genarmdata.py <folder ARM/CheatMenu/data> > armdata.h
import sys,os
d=sys.argv[1]
def rows(fn):
    for l in open(os.path.join(d,fn),encoding='latin1'):
        l=l.strip()
        if not l or l.startswith('#'): continue
        yield l.split()
def cs(s): return '"'+s.replace('\\','\\\\').replace('"','\\"')+'"'
out=['// Dibuat otomatis oleh tools/genarmdata.py dari data ARM CheatMenu (ARM, Grinch_ Cheat Menu). Jangan diedit.',
     '#pragma once','']
m=[(r[0].replace('_',' '),int(r[1])) for r in rows('missions.dat') if len(r)>=2 and r[1].isdigit()]
out.append('struct MissionDef { const char* name; short id; };')
out.append('static const MissionDef kMissions[] = {')
out+=['    {%s,%d},'%(cs(n),i) for n,i in m]
out+=['};','static const int kMissionCount = (int)(sizeof(kMissions) / sizeof(kMissions[0]));','']
c=[(r[0],int(r[1]) if len(r)>1 and r[1].isdigit() else 0) for r in rows('cutscenes.dat')]
out.append('struct CutsceneDef { const char* name; unsigned char area; };')
out.append('static const CutsceneDef kCutscenes[] = {')
out+=['    {%s,%d},'%(cs(n),a) for n,a in c if len(n)<=7]
out+=['};','static const int kCutsceneCount = (int)(sizeof(kCutscenes) / sizeof(kCutscenes[0]));','']
a=[(r[1],r[0]) for r in rows('animations.dat') if len(r)>=2]
groups=[]; seen={}
for ifp,an in a:
    if ifp not in seen: seen[ifp]=len(groups); groups.append([ifp,[]])
    if an not in groups[seen[ifp]][1]: groups[seen[ifp]][1].append(an)
out.append('// animasi per file IFP; nama animasi maks 23 huruf (batas perintah skrip)')
out.append('static const char* const kAnimNames[] = {')
first=[]; k=0
for ifp,ans in groups:
    ans=[x for x in ans if len(x)<=23]
    first.append((ifp,k,len(ans)))
    out.append('    '+', '.join(cs(x) for x in ans)+',')
    k+=len(ans)
out.append('};')
out.append('struct AnimGroupDef { const char* ifp; short first, count; };')
out.append('static const AnimGroupDef kAnimGroups[] = {')
out+=['    {%s,%d,%d},'%(cs(g),f,n) for g,f,n in first if n>0]
out+=['};','static const int kAnimGroupCount = (int)(sizeof(kAnimGroups) / sizeof(kAnimGroups[0]));','']
print('\n'.join(out))
sys.stderr.write('misi %d, cutscene %d, grup animasi %d, animasi %d\n'%(len(m),len([1 for n,_ in c if len(n)<=7]),len(groups),k))
