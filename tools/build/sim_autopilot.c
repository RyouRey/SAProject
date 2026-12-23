// Simulasi lalu lintas untuk mobil jalan sendiri (FixPatch AP1+AP2): gcc -O3 -w -DNCARS=25 -DNPEDS=40 sim_autopilot.c -o s -lm && NODES=folder/Paths ./s benih menit 0.8333 x y basah
// Fisika roda, transmisi, dan data handling dari gamenya (MOBIL=0..5: Admiral, Greenwood, Infernus, Landstalker, Pony, Linerunner). Argumen ke-7 (v) = rinci; ke-8 dan ke-9 = tujuan.
// Hasil: benih, km, km/jam, tabrak mobil, tabrak orang, lampu merah, rem keras, selip, g samping maks, rata-rata, berhenti sendiri, ditabrak, guncangan/km, berhenti/km, melenceng (m)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
static bool quiet=true;
#define LOGI(...) do{ if(!quiet){printf("   [%6.1f s] ", *g_qkMs/1000.0); printf(__VA_ARGS__); puts("");} }while(0)
#define LOGW LOGI
static uintptr_t g_base; static char *g_phMenu; static uint32_t ms=100000, *g_qkMs=&ms; static int area,*g_qkArea=&area; static bool cut,*g_sbCut=&cut,u1,u2,*g_phUser=&u1,*g_phCode=&u2; static float ts=1.0f,*g_sbStep=&ts;
static int g_ok,g_skip; static void (*o_FpTimer)(void); static void (*g_apFrame)(void); static void **g_mgPool;
static char *PED; static char* fped(int i){(void)i;return PED;} static char*(*g_lzPed)(int)=fped;
static char PAD[0x200]; static char* gp(int i){(void)i;return PAD;} static char*(*g_GetPadS)(int)=gp;
static void help(const char*k,uint16_t*t,bool a,bool b,bool c,uint32_t d){(void)k;(void)a;(void)b;(void)c;(void)d; if(quiet)return; printf("   [%6.1f s] PESAN: ",ms/1000.0); for(;*t;t++)putchar(*t); puts("");} static void (*g_SetHelpS)(const char*,uint16_t*,bool,bool,bool,uint32_t)=help;
static void (*g_qkPad)(void*,int16_t,uint8_t,uint32_t);
static char *CAR; static char* veh(int a,bool b){(void)a;(void)b;return CAR;} static char*(*g_sbVehicle)(int,bool)=veh;
static const float* LzMat(const char* e){return *(const float* const*)(e+0x18);}
static void* Sym(void*h,const char*s){(void)h;(void)s;return NULL;} static int HookSlot(const char*n,uint32_t a,uint32_t b,void*c,void**d){(void)n;(void)a;(void)b;(void)c;(void)d;return 1;}
#include "../../AML/FixPatch/src/autopilot.inc"
static char P[0x5000];
static void rd(void*d,size_t n,FILE*f){ if(fread(d,1,n,f)!=n) exit(1); }
static void load(int r){ char p[200]; sprintf(p,"%s/NODES%d.DAT",getenv("NODES")?getenv("NODES"):".",r); FILE*f=fopen(p,"rb"); if(!f)exit(1);
 int h[5]; rd(h,20,f); *(int*)(P+0x1FC8+r*4)=h[0]; *(int*)(P+0x20E8+r*4)=h[1];
 char*n=calloc(h[0]+1,40),b[28]; for(int i=0;i<h[0];i++){ rd(b,28,f); memcpy(n+i*40+16,b+8,20);} *(char**)(P+0x1008+r*8)=n;
 char*l=malloc(h[3]*14+1); rd(l,h[3]*14,f); *(char**)(P+0x1248+r*8)=l;
 char*a=malloc((h[4]+192)*4); if(h[4]){rd(a,(h[4]+192)*4,f);} char*k=malloc(h[4]*2+1); rd(k,h[4]*2,f); char*d=malloc(h[4]+192); if(h[4]) rd(d,h[4]+192,f);
 *(char**)(P+0x1488+r*8)=a; *(char**)(P+0x1B48+r*8)=k; *(char**)(P+0x16C8+r*8)=d; fclose(f);}
#define F(c,t,o) (*(t*)((c)+(o)))
// ---- dunia
#ifndef NCARS
#define NCARS 60
#endif
#ifndef NPEDS
#define NPEDS 70
#endif
enum{NC=NCARS+1,NP=NPEDS}; static double tsum,tcnt,nd,nh;
#define PSTAND 0.8f
static char *VP,*PP; static int8_t vf[NC],pf[NP]; static void *vpool[4],*ppool[4]; static void*vp=vpool,*pp=ppool;
static float VM[NC][16],PM[NP][16]; static float BOX[6]={-1,-2.4f,-0.7f,1,2.4f,0.8f};
static float EB[6]; static const float* col(const char*v){return v==VP?EB:BOX;}
static uint8_t L1(void){uint32_t t=ms/2&16383; return t<5000?0:t<6000?1:2;} static uint8_t L2(void){uint32_t t=ms/2&16383; return t<6000?2:t<11000?0:t<12000?1:2;}
static float wet;
static float rf(void){return (float)(rand()%10001)/10000;}
typedef struct { SmPoint p[60]; int n; float len, ex, ey, edx, edy; } RcPath;
static void RcAdd(RcPath* q,float x,float y){ if(q->n>=60)return; if(!q->n){q->p[q->n++]=(SmPoint){x,y,0};return;} const SmPoint*e=&q->p[q->n-1]; float d=hypotf(x-e->x,y-e->y); if(d<0.05f)return; q->len=e->s+d; q->p[q->n++]=(SmPoint){x,y,q->len}; }
static float RcCross(float ax, float ay, float adx, float ady, float bx, float by, float bdx, float bdy) { // sejauh apa garis a memotong garis b
    const float dir = adx * bdy - ady * bdx;
    return dir == 0 ? -1 : -((ax - bx) * bdy - (ay - by) * bdx) / dir;
}
// Sambung ke titik ruas berikutnya lewat lengkungan yang sama dengan mobil warga di rel (CCurves::CalcCurvePoint)
static void RcLine(RcPath* q, float x, float y, float dx, float dy) {
    const float l = fmaxf(hypotf(dx, dy), 0.01f);
    dx /= l; dy /= l;
    const float ax = q->ex, ay = q->ey, ux = q->edx, uy = q->edy;
    const bool first = !q->n;
    q->ex = x; q->ey = y; q->edx = dx; q->edy = dy;
    if (first) { RcAdd(q, x, y); return; }
    const float a = RcCross(ax, ay, ux, uy, x, y, dx, dy), b = RcCross(x, y, -dx, -dy, ax, ay, ux, uy), dot = ux * dx + uy * dy;
    if (dot > 0.9995f) { RcAdd(q, x, y); return; } // lurus
    if (a > 0 && b > 0) { // lurus, belok, lurus
        const float bend = fminf(fminf(a, b), 6), sx = ax + ux * (a - bend), sy = ay + uy * (a - bend), tx = x - dx * (b - bend), ty = y - dy * (b - bend);
        RcAdd(q, sx, sy);
        const int n = bend > 3 ? 6 : 3;
        for (int i = 1; i <= n; i++) {
            const float t = (float)i / (float)n, k = 1 - t;
            RcAdd(q, (sx + ux * t * bend) * k + (tx - dx * k * bend) * t, (sy + uy * t * bend) * k + (ty - dy * k * bend) * t);
        }
    } else { // bergeser: dua garis dilebur
        const float d = hypotf(x - ax, y - ay);
        const int n = d > 40 ? 10 : 6;
        for (int i = 1; i < n; i++) {
            const float t = (float)i / (float)n, k = 0.5f - 0.5f * cosf(t * 3.14159f);
            RcAdd(q, (ax + ux * t * d) * (1 - k) + (x - dx * (1 - t) * d) * k, (ay + uy * t * d) * (1 - k) + (y - dy * (1 - t) * d) * k);
        }
    }
    RcAdd(q, x, y);
}
typedef struct{ ApNode a,b,c; float s; float x,y,v,want; bool dead; int lane; } Car; static Car tc[NC]; // berjalan dari ruas ab ke ruas bc
static bool linkpos(ApNode a,ApNode b,int lane,float*x,float*y,float*dx,float*dy,const char**l){ int inv,lanes; *l=SmLink(P,a,b,&inv,&lanes); if(!*l||!lanes)return false; SmLane(*l,inv,lane<lanes?lane:lanes-1,x,y,dx,dy); return true; }
static void setm(float*m,float x,float y,float hx,float hy){ memset(m,0,64); m[0]=hy;m[1]=-hx;m[4]=hx;m[5]=hy;m[10]=1;m[12]=x;m[13]=y; }
static float *EM; static bool spawncar(int i,bool any){ for(int t=0;t<60;t++){ int r=rand()%64; const char*n=*(char**)(P+0x1008+r*8); int c=*(int*)(P+0x20E8+r*4); if(!c)continue; ApNode a={(uint16_t)r,(uint16_t)(rand()%c)}; const char*q=n+a.index*40; if(ApWater(q)||ApParking(q)||(q[0x20]&0x30))continue; float dx=ApNodeX(q)-EM[12],dy=ApNodeY(q)-EM[13],d=hypotf(dx,dy); if(d>230||d<(any?25:120)){ if(t<59) { // pilih ulang di sekitar
   static ApNode near[4000]; static int nn; static float ox=1e9,oy; if(hypotf(ox-EM[12],oy-EM[13])>40){ nn=0; ox=EM[12];oy=EM[13]; for(int R=0;R<64;R++){const char*z=*(char**)(P+0x1008+R*8);int k=*(int*)(P+0x20E8+R*4); for(int j=0;j<k&&nn<4000;j++){const char*w=z+j*40; if(fabsf(ApNodeX(w)-ox)<230&&fabsf(ApNodeY(w)-oy)<230&&!ApWater(w)&&!ApParking(w)&&!(w[0x20]&0x30))near[nn++]=(ApNode){(uint16_t)R,(uint16_t)j};}} } if(!nn)return false; a=near[rand()%nn]; q=ApNodeAt(P,a); d=hypotf(ApNodeX(q)-EM[12],ApNodeY(q)-EM[13]); if(d<(any?25:120))continue; } }
  ApNode b,e; if(!SmWalk(P,(ApNode){0xFFFF,0},a,1,0,&b)||!SmWalk(P,a,b,1,0,&e))continue; float x,y,ux,uy; const char*l; Car*k=&tc[i]; k->lane=rand()%3; if(!linkpos(a,b,k->lane,&x,&y,&ux,&uy,&l))continue; bool hit=false; for(int j=0;j<NC;j++)if(j!=i&&vf[j]>=0&&hypotf(VM[j][12]-x,VM[j][13]-y)<9)hit=true; if(hit)continue;
  k->a=a;k->b=b;k->c=e;k->x=x;k->y=y;k->v=0;k->s=0; k->want=(13+rf()*8)*0.83f;k->dead=rf()<0.03f; if(k->dead)k->want=0; setm(VM[i],x,y,ux,uy); vf[i]=0; F(VP+i*0xC68,char*,0x5A0)=k->dead?NULL:PED; F(VP+i*0xC68,uint8_t,0x5A)=2|(3<<3); return true;} vf[i]=-128; return false; }
static const char* PedNode(ApNode n){ return n.region<64&&n.index<*(int*)(P+0x1FC8+n.region*4)?*(char**)(P+0x1008+n.region*8)+n.index*40:NULL; }
static int lanesof(ApNode a,ApNode b);
static void traffic(float dt){ for(int i=1;i<NC;i++){ Car*k=&tc[i]; char*v=VP+i*0xC68; if(vf[i]<0||hypotf(VM[i][12]-EM[12],VM[i][13]-EM[13])>250){spawncar(i,false);continue;} float X,Y,dx,dy; const char*l; if(!linkpos(k->b,k->c,k->lane,&X,&Y,&dx,&dy,&l)){vf[i]=-128;continue;}
  float X0,Y0,dx0,dy0; const char*l0; if(!linkpos(k->a,k->b,k->lane,&X0,&Y0,&dx0,&dy0,&l0)){vf[i]=-128;continue;} RcPath q={0}; RcLine(&q,X0,Y0,dx0,dy0); RcLine(&q,X,Y,dx,dy);
  if(q.n<2||k->s>=q.len){ ApNode n; if(!SmWalk(P,k->b,k->c,dx,dy,&n)){vf[i]=-128;continue;} k->s=q.n<2?0:k->s-q.len; k->a=k->b;k->b=k->c;k->c=n; continue; }
  int pi=1; while(pi<q.n-1&&q.p[pi].s<k->s)pi++; { float u=(k->s-q.p[pi-1].s)/(q.p[pi].s-q.p[pi-1].s); k->x=q.p[pi-1].x+(q.p[pi].x-q.p[pi-1].x)*u; k->y=q.p[pi-1].y+(q.p[pi].y-q.p[pi-1].y)*u; } float hl_=q.p[pi].s-q.p[pi-1].s,hx=(q.p[pi].x-q.p[pi-1].x)/hl_,hy=(q.p[pi].y-q.p[pi-1].y)/hl_; { float a0=atan2f(VM[i][5],VM[i][4]),t=atan2f(hy,hx)-a0; while(t>3.1416f)t-=6.2832f; while(t<-3.1416f)t+=6.2832f; a0+=fminf(fmaxf(t,-3*dt),3*dt); hx=cosf(a0);hy=sinf(a0); } float d=q.len-k->s,t=0; int sp_=ApNodeAt(P,k->b)?(uint8_t)ApNodeAt(P,k->b)[0x21]>>4&3:1; float rm=sp_==3?0.5f:sp_==0?0.65f:sp_==2?2.3f:1;
  float want=k->want*rm; (void)t; bool ye; if(SmStopLine(l,k->c,&ye)&&d<14)want=0; for(int j=0;j<NC;j++)if(j!=i&&vf[j]>=0){ float x=VM[j][12]-k->x,y=VM[j][13]-k->y,s=x*hx+y*hy,e=fabsf(x*hy-y*hx),kr=fabsf(VM[j][4]*hx+VM[j][5]*hy); if(j&&kr<0.75f&&j>i)continue; /* persimpangan: nomor kecil duluan */ if(s>0&&s<5+k->v*1.2f+(kr<0.75f?0:0)&&e<1.9f+(j==0&&kr<0.75f?1.2f:0))want=0; } for(int j=0;j<NP;j++)if(pf[j]>=0){float x=PM[j][12]-k->x,y=PM[j][13]-k->y,s=x*hx+y*hy,e=fabsf(x*hy-y*hx); if(s>0&&s<4+k->v*1.2f&&e<1.6f)want=0;}
  static float diam[NC]; bool merah=SmStopLine(l,k->c,&ye); if(k->v<0.2f&&!k->dead)diam[i]+=dt*(merah?0.5f:1); else if(k->v>1)diam[i]=0; if(diam[i]>25){diam[i]=0;vf[i]=-128;continue;} /* macet total: gamenya juga membuang mobil begini */ if(!k->dead){tsum+=k->v;tcnt++;} if(k->dead)want=0; k->v+=fminf(fmaxf(want-k->v,-29*dt),2.1f*dt); k->s+=k->v*dt; { static bool st[NC]; if(!k->dead){ nd+=k->v*dt; if(k->v<0.3f){if(!st[i]){nh++;st[i]=true;}} else if(k->v>2)st[i]=false; } } setm(VM[i],k->x,k->y,hx,hy); F(v,float,0x68)=hx*k->v/50;F(v,float,0x6C)=hy*k->v/50; }
 /* pejalan kaki asli: menyusuri titik jalur orang di NODES*.DAT, 1.0-1.8 m/s, sebagian berdiri */
 { static ApNode near[6000]; static int nn; static float ox=1e9,oy; if(hypotf(ox-EM[12],oy-EM[13])>40){ nn=0;ox=EM[12];oy=EM[13]; for(int R=0;R<64;R++){const char*z=*(char**)(P+0x1008+R*8);int a=*(int*)(P+0x20E8+R*4),b=*(int*)(P+0x1FC8+R*4); for(int j=a;j<b&&nn<6000;j++){const char*w=z+j*40; if(fabsf(ApNodeX(w)-ox)<110&&fabsf(ApNodeY(w)-oy)<110)near[nn++]=(ApNode){(uint16_t)R,(uint16_t)j};}} }
   static ApNode na[NP],nb[NP]; static float sp[NP],side[NP],stand[NP]; static bool on[NP]; for(int i=NP/4;i<NP;i++){ if(!nn)break; if(pf[i]<0||!on[i]||hypotf(PM[i][12]-EM[12],PM[i][13]-EM[13])>120){ ApNode a=near[rand()%nn]; const char*z=PedNode(a); if(hypotf(ApNodeX(z)-EM[12],ApNodeY(z)-EM[13])<35||!ApLinks(z))continue; int l; na[i]=a; nb[i]=a; sp[i]=1+rf()*0.8f; side[i]=(rf()-0.5f)*2; stand[i]=0; setm(PM[i],ApNodeX(z)+side[i],ApNodeY(z)+side[i],1,0); pf[i]=0; on[i]=true; F(PP+i*0x9C8,float,0x6AC)=100; (void)l; }
     const char*z=PedNode(nb[i]); float X=ApNodeX(z)+side[i],Y=ApNodeY(z)+side[i],dx=X-PM[i][12],dy=Y-PM[i][13],d=hypotf(dx,dy),v=sp[i]; if(d<0.4f){ ApNode q=na[i];int l; for(int t=0;t<6;t++){ if(!ApNeighbour(P,nb[i],z,rand()%ApLinks(z),&q,&l))break; if(!ApSame(q,na[i])||ApLinks(z)<2)break; } na[i]=nb[i]; if(PedNode(q))nb[i]=q; if(rf()<0.15f)stand[i]=5+rf()*20; d=9; dx=dy=0; v=0; } if(stand[i]>0){stand[i]-=dt;v=0;}
     float vx=dx/d*v,vy=dy/d*v; PM[i][12]+=vx*dt;PM[i][13]+=vy*dt; F(PP+i*0x9C8,float,0x68)=vx/50;F(PP+i*0x9C8,float,0x6C)=vy/50; } }
 for(int i=0;i<NP/4;i++){ static float left[NP],vx[NP],vy[NP]; if(pf[i]<0||left[i]<0||hypotf(PM[i][12]-EM[12],PM[i][13]-EM[13])>120){ int j=1+rand()%(NC-1); if(vf[j]<0)continue; // menyeberang di dekat jalan
   float s=20+rf()*60,x=VM[j][12]+VM[j][4]*s,y=VM[j][13]+VM[j][5]*s; if(hypotf(x-EM[12],y-EM[13])<35)continue; float e=rf()<0.5f?1:-1,sp=0.9f+rf()*0.9f; if(rf()<PSTAND)sp=0; vx[i]=-VM[j][5]*e*sp;vy[i]=VM[j][4]*e*sp; if(!sp&&rf()>0.08f){ int la=lanesof(tc[j].b,tc[j].c),ln=tc[j].lane<la?tc[j].lane:la-1; e=1; float o=(la-1-ln)*5.4f+4.6f+4*rf(); x+=VM[j][5]*o; y-=VM[j][4]*o; } else { float o=sp?11:7.5f+3*rf(); x+=VM[j][5]*e*o; y-=VM[j][4]*e*o; } left[i]=sp?22/sp:40; setm(PM[i],x,y,1,0); pf[i]=0; F(PP+i*0x9C8,float,0x6AC)=100; }
   left[i]-=dt; PM[i][12]+=vx[i]*dt; PM[i][13]+=vy[i]*dt; F(PP+i*0x9C8,float,0x68)=vx[i]/50; F(PP+i*0x9C8,float,0x6C)=vy[i]/50; } }
// ---- tiruan AI game, disalin dari alurnya SteerAICarWithPhysicsFollowPath
static float wrap(float a){while(a>3.14159f)a-=6.28319f;while(a<-3.14159f)a+=6.28319f;return a;}
static float smul(float a,float mx,float mn,float ms_){a=fabsf(wrap(a));a=fmaxf(a-mx,0);float r=1-a/(mn-mx)*(1-ms_);return a>mn-mx?ms_:r;}
static const char* rawlink(uint16_t a){ if(a==0xFFFF)return NULL; return *(char**)(P+0x1248+(a>>10)*8)+(a&0x3FF)*14; }
static uint16_t linkid(ApNode a,ApNode b){ const char*n=ApNodeAt(P,a); for(int i=0;i<ApLinks(n);i++){ApNode q;int l;ApNeighbour(P,a,n,i,&q,&l); if(ApSame(q,b))return (*(uint16_t**)(P+0x1B48+a.region*8))[*(int16_t*)(n+0x18)+i];} return 0xFFFF; }
static int lanesof(ApNode a,ApNode b){int i,l=0; SmLink(P,a,b,&i,&l); return l;} static int8_t invof(ApNode a,ApNode b){return a.region<b.region||(a.region==b.region&&a.index<b.index)?-1:1;}
static bool pick(char*c){ ApNode *o=&F(c,ApNode,0x4C0),*n=&F(c,ApNode,0x4C4),*L=&F(c,ApNode,0x528); int16_t*k=&F(c,int16_t,0x548); F(c,int8_t,0x501)=(uint8_t)ApNodeAt(P,*n)[0x21]>>4&3; ApNode x;
 if(F(c,int8_t,0x4EA)==8){ if(*k<1)return true; x=L[0]; (*k)--; memmove(L,L+1,*k*4);} else if(!SmWalk(P,*o,*n,EM[4],EM[5],&x))x=*o;
 F(c,ApNode,0x4C8)=*o; *o=*n;*n=x; F(c,uint16_t,0x4D8)=F(c,uint16_t,0x4D4); F(c,uint16_t,0x4D4)=F(c,uint16_t,0x4D6); F(c,int8_t,0x4E4)=F(c,int8_t,0x4E5); F(c,int8_t,0x4E5)=F(c,int8_t,0x4E6); F(c,int8_t,0x4E7)=F(c,int8_t,0x4E8); F(c,uint16_t,0x4D6)=linkid(*o,*n); if(F(c,uint16_t,0x4D6)==0xFFFF){printf("GAGAL: titik tidak bersambung\n");exit(1);} F(c,int8_t,0x4E6)=invof(*o,*n); int la=lanesof(*o,*n); int8_t*nl=&F(c,int8_t,0x4E8); if(!(rand()&0x600))*nl+=rand()&1?1:-1; if(*nl>la-1)*nl=la-1; if(*nl<0)*nl=0; return false; }
static bool stopat(char*c,uint16_t lk,ApNode into,int8_t inv,float reach){ const char*l=rawlink(lk); bool y; if(!l||!SmStopLine(l,into,&y))return false; float o=((EM[12]-*(int16_t*)l/8.f)*(int8_t)l[8]+(EM[13]-*(int16_t*)(l+2)/8.f)*(int8_t)l[9])*0.01f; (void)c; return inv==-1?o>0&&o<reach:o<0&&o>-reach; }
static void heading(char*c,float x,float y){ float a=atan2f(y-EM[13],x-EM[12])-atan2f(EM[5],EM[4]); a=wrap(a); float ms_=fminf(0.9f-fminf(hypotf(F(c,float,0x68),F(c,float,0x6C)),0.4f),0.7f); F(c,float,0x600)=fminf(fmaxf(a,-ms_),ms_); }
static void steer(char*c){ int8_t mi=F(c,int8_t,0x4EA),act=F(c,int8_t,0x4EB); float*v=&F(c,float,0x68),*st=&F(c,float,0x600),*g=&F(c,float,0x608),*b=&F(c,float,0x60C); float sp=(v[0]*EM[4]+v[1]*EM[5])*60;
 if(act){ if(act==1||act==24){*g=0;*st=0;*b=act==1?0.2f:1; if(ms>F(c,uint32_t,0x4EC)){F(c,int8_t,0x4EB)=0;F(c,uint32_t,0x4DC)=ms;} return;} *g=act>=13&&act<=14?-0.75f:-0.5f;*b=0; if(act!=13&&act!=14&&v[0]*EM[4]+v[1]*EM[5]>0.04f){*g=0;*b=0.5f;} *st=act==13?0.7f:act==14?-0.7f:0; if(ms>F(c,uint32_t,0x4EC)){F(c,int8_t,0x4EB)=0;F(c,uint32_t,0x4DC)=ms;} return; }
 float cs=F(c,uint8_t,0x500),mult=F(c,float,0x504),tr=1; F(c,uint8_t,0x50B)&=~3;
 if(mi==9){ heading(c,F(c,float,0x51C),F(c,float,0x520)); float q=cs*mult*0.5f; *g=q>sp?fminf((q-sp)*0.125f,1):0; *b=q>sp?0:fminf((sp-q)/12,0.5f); return; }
 const char*l=rawlink(F(c,uint16_t,0x4D4)),*k=rawlink(F(c,uint16_t,0x4D6)); float ox,oy,odx,ody,nx,ny,ndx,ndy; SmLane(l,F(c,int8_t,0x4E5),F(c,int8_t,0x4E7),&ox,&oy,&odx,&ody); SmLane(k,F(c,int8_t,0x4E6),F(c,int8_t,0x4E8),&nx,&ny,&ndx,&ndy);
 float dX=EM[12]-ox,dY=EM[13]-oy,D=hypotf(dX,dY),ex=nx-ox,ey=ny-oy,E=hypotf(ex,ey),dp=ex*dX+ey*dY; if(D<5||(dp>0&&D<8)||dp/(D*E+1e-6f)>0.7f){ if(pick(c)){F(c,int8_t,0x4EA)=9;heading(c,F(c,float,0x51C),F(c,float,0x520));return;} l=rawlink(F(c,uint16_t,0x4D4));k=rawlink(F(c,uint16_t,0x4D6)); SmLane(l,F(c,int8_t,0x4E5),F(c,int8_t,0x4E7),&ox,&oy,&odx,&ody); SmLane(k,F(c,int8_t,0x4E6),F(c,int8_t,0x4E8),&nx,&ny,&ndx,&ndy); D=hypotf(EM[12]-ox,EM[13]-oy); }
 float tx=ox,ty=oy; if(D<=40){tx-=odx*D*0.35f;ty-=ody*D*0.35f;} heading(c,tx,ty);
 if(F(c,int8_t,0x4E9)==5){ float best=1e9,sd=0; for(int j=1;j<NC;j++)if(vf[j]>=0){float x=VM[j][12]-EM[12],y=VM[j][13]-EM[13],s=x*EM[4]+y*EM[5],e=x*EM[5]-y*EM[4]; if(s>0&&s<16&&fabsf(e)<2.6f&&s<best){best=s;sd=e;}} if(best<1e8)*st+=sd>0?0.5f:-0.5f; }
 else { float M=cs*mult,lim=M; for(int j=1;j<NC;j++){ bool pd=j>=NC; if(pd?pf[j-NC]<0:vf[j]<0)continue; const float*q=pd?PM[j-NC]:VM[j]; const float*w=&F(pd?PP+(j-NC)*0x9C8:VP+j*0xC68,float,0x68); float x=q[12]-EM[12],y=q[13]-EM[13]; if(fabsf(x)>14||fabsf(y)>14)continue; float s=x*EM[4]+y*EM[5]; if(s<0)continue; float hl=pd?0.4f:2.4f*fabsf(q[4]*EM[4]+q[5]*EM[5])+fabsf(q[4]*EM[5]-q[5]*EM[4]),hw=pd?0.4f:2.4f*fabsf(q[4]*EM[5]-q[5]*EM[4])+fabsf(q[4]*EM[4]+q[5]*EM[5]); float T=99; for(float t=0;t<1.5f;t+=0.05f){ float px=x+(w[0]*60-EM[4]*M)*t,py=y+(w[1]*60-EM[5]*M)*t,a=px*EM[4]+py*EM[5],e=fabsf(px*EM[5]-py*EM[4]); if(a<hl+2.4f&&a>-hl-2.4f&&e<hw+1){T=t;break;} } if(T<1.5f){ F(c,uint8_t,0x50B)|=pd?2:1; lim=T<1/M?0:T<3/M?fminf(lim,1):fminf(lim,fmaxf((T-0.2f)/1.3f,0)*M);} } for(int j=0;j<NP;j++)if(pf[j]>=0){ float x=PM[j][12]-EM[12],y=PM[j][13]-EM[13]; if(fabsf(x)>14||fabsf(y)>14)continue; float f=x*EM[4]+y*EM[5]-2.4f,e=fabsf(x*EM[5]-y*EM[4]); if(f>0&&f<sp/60*200&&e<=1.5f&&f<13){ lim=fminf(lim,fmaxf(1,fmaxf(f-1,0)/13*M)); F(c,uint8_t,0x50B)|=2; if(f<4){F(c,int8_t,0x4EB)=1;F(c,uint32_t,0x4EC)=ms+4000;} if(f<2.5f){F(c,int8_t,0x4EB)=24;F(c,uint32_t,0x4EC)=ms+4000;} } }
  tr=lim/cs; }
 if(stopat(c,F(c,uint16_t,0x4D4),F(c,ApNode,0x4C0),F(c,int8_t,0x4E5),12)||stopat(c,F(c,uint16_t,0x4D6),F(c,ApNode,0x4C4),F(c,int8_t,0x4E6),12)){F(c,uint32_t,0x4DC)=ms;tr=0;}
 float h=atan2f(EM[5],EM[4]),m1=smul(atan2f(oy-EM[13],ox-EM[12])-h,0.4f,1.2f,0.4f),m2=smul(atan2f(ody,odx)-atan2f(ndy,ndx),0.1f,1.2f,0.4f); m2=D>40||cs<12?1:1-(1-m2)*(1-D/40); float rq=fminf(fminf(m1,m2),tr)*cs,df=rq-sp; *b=0; if(rq<0.05f&&df<0.03f){*b=1;*g=0;} else if(df>0)*g=fminf(df*(sp<2?0.25f:0.125f),1); else{*g=0;*b=fminf(-df/12,0.5f);} }
static void join(char*c){ ApNode n=ApNearest(P,EM[12],EM[13]),b=n; float best=-1e9; const char*a=ApNodeAt(P,n); for(int i=0;i<ApLinks(a);i++){ApNode q;int l;ApNeighbour(P,n,a,i,&q,&l);const char*z=ApNodeAt(P,q); if(!z)continue; float d=((ApNodeX(z)-ApNodeX(a))*EM[4]+(ApNodeY(z)-ApNodeY(a))*EM[5])/hypotf(ApNodeX(z)-ApNodeX(a),ApNodeY(z)-ApNodeY(a))+(lanesof(n,q)?0:-5); if(d>best){best=d;b=q;}} ApNode v; if(!SmWalk(P,b,n,-EM[4],-EM[5],&v))v=b; F(c,ApNode,0x4C8)=(ApNode){0xFFFF,0}; F(c,ApNode,0x4C0)=n;F(c,ApNode,0x4C4)=b;F(c,int16_t,0x548)=0; F(c,uint16_t,0x4D4)=linkid(n,v);F(c,int8_t,0x4E5)=invof(v,n);F(c,uint16_t,0x4D6)=linkid(n,b);F(c,int8_t,0x4E6)=invof(n,b);F(c,int8_t,0x4E7)=F(c,int8_t,0x4E8)=0; }
// ---- fisika mobil kita + catatan
static float V,W,vlat; static double dist,tm_,sumlat,wlat2; static double jk,offs,offt; static int halts; static int hitby,hitcar,hitped,redrun,hard,slide; static float maxlat,maxbr; static bool wall;
typedef struct{const char*n;float mass,turn,trac,loss,bias,acc,brk,bbias,lock,top;int gears;char drv;float hl,hw;} Hand;
static const Hand HD[]={{"ADMIRAL",1650,3851,.65,.90,.51,22,8.5,.52,30,165,5,'F',2.4,1},{"GREENWOO",1600,4000,.70,.80,.52,20,5.4,.60,30,160,4,'R',2.6,1},{"INFERNUS",1400,2725,.70,.80,.50,30,11,.51,30,240,5,'4',2.4,1},{"LANDSTAL",1700,5008,.75,.85,.50,25,6.2,.60,35,160,5,'4',2.4,1.05},{"PONY",2600,8667,.55,.90,.50,15,6,.80,30,160,5,'R',2.6,1.05},{"LINERUN",3800,19953,.95,.65,.40,25,8,.30,25,120,5,'R',4.2,1.5}};
static int hd; static float VX,VY,HX,HY; static int wst[4]; static char HB[0xE0]; static float roadz(void){ // kemiringan jalan searah mobil
 const char*a=ApNodeAt(P,F(CAR,ApNode,0x4C8)),*b=ApNodeAt(P,F(CAR,ApNode,0x4C0)); if(!a||!b)return 0; float x=ApNodeX(b)-ApNodeX(a),y=ApNodeY(b)-ApNodeY(a),d=hypotf(x,y); if(d<3)return 0; float z=(*(int16_t*)(b+0x14)-*(int16_t*)(a+0x14))/8.f; return z/d*(x*EM[4]+y*EM[5])/d; }
static void phys(char*c,uint8_t w_){ (void)w_; const Hand*h=&HD[hd]; float dt=ts/50; float o=V;
 float st=F(c,float,0x600),g=F(c,float,0x608),b=F(c,float,0x60C),fs=VX*EM[4]+VY*EM[5]; // satuan: m per 1/50 s
 float ad=0.004f*h->trac/4; if(fs>0.01f){ float lm=fminf(1,ad*16*4.5f/(fs*fs)); lm=fminf(asinf(lm)/(h->lock*0.01745f),1); float rd=VX*EM[5]-VY*EM[4]; if((st<0&&rd>0.05f)||(st>0&&rd<-0.05f))lm=1; st*=lm; }
 float mv=h->top*0.00555556f,gf=1.f/h->gears,v1=mv*gf*0.5f; int gr=0; if(fs<-0.01f&&g<0)gr=0; else { gr=1; while(gr<h->gears&&fs>v1+(mv-v1)*(gf*gr)*0.9f)gr++; } float sc=gr==0?4.5f:1+3*powf(1-(gr-1.f)/(h->gears-1.f),2); float dr=g*h->acc*0.0004f*(h->drv=='4'?0.25f:0.5f)*sc/2.5f*ts; if(fs>mv||fs<-0.2f)dr=0; float fr=b*h->brk*0.0004f*ts;
 float dvx=0,dvy=0,dw=0; bool sl=false; for(int i=0;i<4;i++){ bool front=i<2; float px=(i&1?0.8f:-0.8f),py=front?1.45f:-1.4f, ox=EM[5]*px+EM[4]*py,oy=-EM[4]*px+EM[5]*py; float wx=VX-W*oy/50,wy=VY+W*ox/50; float a=front?st:0,fx=EM[4]*cosf(a)-EM[5]*sinf(a),fy=EM[4]*sinf(a)+EM[5]*cosf(a),rx=fy,ry=-fx; bool dv=h->drv=='4'||(h->drv=='F')==front; float th=dv?dr:0,br=fr*(front?2*h->bbias:2-2*h->bbias),al=ad*4.5f*(1-0.25f*wet)*(front?2*h->bias:2-2*h->bias)*ts; bool bk=br>0,dn=!bk&&th!=0; int old=wst[i]; if(old){al*=h->loss; if(old==2)al*=1-fabsf(g)*0.2f;} wst[i]=0; float af=wx*fx+wy*fy,ar=wx*rx+wy*ry,sr=-ar/4,sf=0; if(dn){sf=th; sr=fminf(fmaxf(sr,-al),al);} else if(af!=0){ sf=-af/4; if(!bk&&fabsf(g)<0.01f)br=0.0001f*ts; if(br<=al)sf=fminf(fmaxf(sf,-br),br); else if(fabsf(af)>0.005f)wst[i]=3; } float mg=sr*sr+sf*sf; if(mg>al*al){ if(wst[i]!=3)wst[i]=dn&&fabsf(sf)>al*0.3f*(af>0.15f&&(i==0||i==2)?2:1)?2:1; float k=al/sqrtf(mg)*(old?1:h->loss); sf*=k;sr*=k; if(wst[i]==1||wst[i]==3)sl=true; }
  float ix=rx*sr+fx*sf,iy=ry*sr+fy*sf; dvx+=ix;dvy+=iy; float n=hypotf(ix,iy); if(n>1e-7f){ float cr=(ox*iy-oy*ix)/n; float mr=1/(1/h->mass+cr*cr/h->turn); dw+=cr*n*mr/h->turn*50; } }
 VX+=dvx-0.008f*roadz()*EM[4]*ts; VY+=dvy-0.008f*roadz()*EM[5]*ts; float sp=hypotf(VX,VY); VX-=VX*sp*0.001f*ts; VY-=VY*sp*0.001f*ts; W+=dw; W*=powf(0.99f,ts);
 float hd_=atan2f(EM[5],EM[4])+W*dt; float nx=EM[12]+VX*50*dt,ny=EM[13]+VY*50*dt; setm(EM,nx,ny,cosf(hd_),sinf(hd_)); V=(VX*EM[4]+VY*EM[5])*50; F(c,float,0x68)=VX; F(c,float,0x6C)=VY; float lat=fabsf(V*W); (void)b;
 static float da,cool; da+=((V-o)/dt-da)*fminf(dt*10,1); cool-=dt; if(da<-11&&cool<0){hard++;cool=2;LOGI("REM KERAS v=%.1f rencana=%.1f aim=%.1f sebab=%s panik=%d rem=%.2f lampu=%.1f kuning=%d wait=%d",V,g_smPlan.v,g_smPlan.aim,g_smHold?g_smHold:"-",g_smPlan.panic,b,g_smPlan.light,g_smPath.yellow,g_apWait);} static float cs; cs-=dt; sl=fabsf(VX*EM[5]-VY*EM[4])*50>2; if(sl&&V>5&&cs<0){slide++;cs=2;LOGI("SELIP v=%.1f st=%.2f gas=%.2f rem=%.2f lat=%.1f roda=%d%d%d%d rencana=%.1f off=%.1f",V,st,g,F(c,float,0x60C),lat,wst[0],wst[1],wst[2],wst[3],g_smPlan.v,g_smPath.off);} maxlat=fmaxf(maxlat,lat); maxbr=fmaxf(maxbr,-da); dist+=fabsf(V)*dt; tm_+=dt; wlat2+=lat*lat*dt; { static float pa; float A=(V-o)/dt; static float fa; fa+=(A-fa)*fminf(dt*10,1); jk+=fabsf(fa-pa); pa=fa; static bool stp; if(V<0.3f){ if(!stp){halts++;stp=true;} } else if(V>2)stp=false; if(V>2){offs+=g_smPath.off*g_smPath.off*dt;offt+=dt;} } }
static void judge(float dt){ static float hc[NC],hp[NP]; for(int i=1;i<NC;i++){hc[i]-=dt; if(vf[i]<0)continue; const float*q=VM[i]; float x=q[12]-EM[12],y=q[13]-EM[13],s=x*EM[4]+y*EM[5],e=fabsf(x*EM[5]-y*EM[4]),cc=fabsf(q[4]*EM[4]+q[5]*EM[5]),sn=fabsf(q[4]*EM[5]-q[5]*EM[4]); if(s>1.5f&&s<2.4f+2.4f*cc+sn-0.15f&&e<1+2.4f*sn+cc-0.25f){ float D_=hypotf(x,y),ce=V*(EM[4]*x+EM[5]*y)/D_,co=-tc[i].v*(q[4]*x+q[5]*y)/D_; if(hc[i]<0&&V>1&&ce<co){hitby++; hc[i]=8;} if(hc[i]<0&&V>1){hitcar++; LOGI("TABRAK mobil v=%.1f lawan %.1f sudut %.2f mati=%d s=%.1f sisi=%.1f lewat=%d act=%d rencana=%.1f sebab=%s off=%.1f",V,tc[i].v,sn,tc[i].dead,s,x*EM[5]-y*EM[4],g_smPass,F(CAR,int8_t,0x4EB),g_smPlan.v,g_smHold?g_smHold:"-",g_smPath.off);} hc[i]=8; } } for(int i=0;i<NP;i++){hp[i]-=dt; if(pf[i]<0)continue; float x=PM[i][12]-EM[12],y=PM[i][13]-EM[13],s=x*EM[4]+y*EM[5],e=fabsf(x*EM[5]-y*EM[4]); if(s>1.5f&&s<2.7f&&e<1.2f){ if(hp[i]<0&&V>1.5f){hitped++; LOGI("TABRAK orang v=%.1f",V);} hp[i]=8; } }
 static uint16_t was; static float mind; uint16_t L=F(CAR,uint16_t,0x4D4); if(L!=was){ if(was&&was!=0xFFFF&&V>3){ const char*l=rawlink(was); bool y; ApNode into=F(CAR,ApNode,0x4C8); if(SmStopLine(l,into,&y)&&!y){redrun++;LOGI("MERAH v=%.1f lampu=%.1f path.light=%.1f kuning=%d act=%d",V,g_smPlan.light,g_smPath.light,g_smPath.yellow,F(CAR,int8_t,0x4EB));} } was=L; } (void)mind; }
static char RAD[0x30*10]; static char* radp=RAD; static char MENU[0x100]; static bool ihorn(char*p,bool b){(void)p;(void)b;return false;} static int16_t zero(char*p){(void)p;return 0;} static bool noexit(char*p){(void)p;return false;} static void need(char*p,float a,float b,float c,float d){(void)a;(void)b;(void)c;(void)d;*(bool*)(p+0x4C90)=true;} static bool loaded(char*p,float a,float b,float c,float d){(void)p;(void)a;(void)b;(void)c;(void)d;return true;}
static const char**H_n; static float*H_t;
static void frame(void){ ms+=(uint32_t)(20*ts+0.5f); traffic(ts/50); h_ApCar(CAR,0); judge(ts/50); if(fabsf(V)<0.3f&&g_apCar){ const char*h=g_smHold?g_smHold:(g_apWait?"AI":"lain"); static const char*nm[12];static float tt[12]; extern void lapor(void); int i=0; for(;i<12&&nm[i]&&strcmp(nm[i],h);i++); nm[i]=h; tt[i]+=ts/50; H_n=nm;H_t=tt; } }
int main(int ac,char**av){ int seed=ac>1?atoi(av[1]):1; float mins=ac>2?atof(av[2]):10; ts=ac>3?atof(av[3]):0.8333f; float X=ac>4?atof(av[4]):2495,Y=ac>5?atof(av[5]):-1670; wet=ac>6?atof(av[6]):0; quiet=!(ac>7); srand(seed); for(int r=0;r<64;r++)load(r); PED=calloc(1,0xA00); g_phMenu=MENU; g_base=(uintptr_t)&radp-0x84C7D0; VP=calloc(NC,0xC68);PP=calloc(NP,0x9C8); vpool[0]=VP;vpool[1]=vf;*(int*)&vpool[2]=NC;ppool[0]=PP;ppool[1]=pf;*(int*)&ppool[2]=NP; memset(vf,-128,NC);memset(pf,-128,NP); for(int i=0;i<NC;i++)F(VP+i*0xC68,float*,0x18)=VM[i]; for(int i=0;i<NP;i++)F(PP+i*0x9C8,float*,0x18)=PM[i]; g_smCars=(void**)&vp;g_mgPool=(void**)&pp;g_smCol=col;g_smLight1=L1;g_smLight2=L2;g_smWet=&wet; g_apPaths=P;g_apSteer=steer;g_apJoin=join;g_apNeed=need;g_apLoaded=loaded;g_apHorn=ihorn;g_apGasIn=zero;g_apBrakeIn=zero;g_apHandIn=zero;g_apSteerIn=zero;g_apExitIn=noexit;o_ApCar=phys;
 CAR=VP; EM=VM[0]; vf[0]=0; F(CAR,char*,0x5A0)=PED; F(CAR,uint8_t,0x5A)=2; hd=getenv("MOBIL")?atoi(getenv("MOBIL")):0; F(CAR,float,0xB0)=HD[hd].mass; EB[0]=-HD[hd].hw;EB[3]=HD[hd].hw;EB[1]=-HD[hd].hl;EB[4]=HD[hd].hl; F(CAR,char*,0x4A8)=HB; F(HB,float,0x28)=HD[hd].trac; F(HB,float,0x7C)=HD[hd].acc*0.0004f*(HD[hd].drv=='4'?0.25f:0.5f); F(HB,float,0x94)=HD[hd].brk*0.0004f; ApNode s=ApNearest(P,X,Y); const char*q=ApNodeAt(P,s); ApNode t; SmWalk(P,(ApNode){0xFFFF,0},s,1,0,&t); float x,y,dx,dy;const char*l; if(!linkpos(s,t,0,&x,&y,&dx,&dy,&l)){x=ApNodeX(q);y=ApNodeY(q);dx=1;dy=0;} setm(EM,x,y,dx,dy); for(int i=1;i<NC;i++)spawncar(i,true);
 float tx=ac>8?atof(av[8]):0; if(tx){ *(int*)(MENU+0x68)=7<<16|3; char*r=RAD+0x90; *(uint16_t*)(r+0x14)=7;r[0x29]=2;*(float*)(r+8)=tx;*(float*)(r+12)=atof(av[9]); }
 ApStart(CAR,PAD); int stops=0; for(uint32_t e=ms+(uint32_t)(mins*60000);ms<e;){ frame(); static int tk; if(!quiet&&++tk%(getenv("TIK")?atoi(getenv("TIK")):60)==0){ printf("%.1f v=%.1f rencana=%.1f off=%.2f tik=%.1f aim=%.1f lampu=%.1f sebab=%s lead=%.1f gap=%.1f gas=%.2f rem=%.2f setir=%.2f act=%d weave=%d roam=%d n=%d len=%.0f wait=%d blk=%d pos=%.0f,%.0f\n",ms/1000.0,V,g_smPlan.v,g_smPath.off,g_smPlan.corner,g_smPlan.aim>999?-1:g_smPlan.aim,g_smPlan.light,g_smHold?g_smHold:"-",g_smPlan.lead,g_smPlan.leadGap>999?-1:g_smPlan.leadGap,F(CAR,float,0x608),F(CAR,float,0x60C),F(CAR,float,0x600),F(CAR,int8_t,0x4EB),0,g_apRoam,g_smPath.n,g_smPath.len,g_apWait,g_smPass,EM[12],EM[13]); if(g_smHold&&g_smPlan.by){const SmBox*b=g_smPlan.by;printf("     HALANG %s %s mati=%d v=%.1f searah=%.1f s=%.1f sisi=%.1f along=%.1f across=%.1f off=%.1f stop=%.0f\n",g_smHold,b->ped?"orang":"mobil",b->dead,hypotf(b->vx,b->vy),b->ahead,b->s,b->side,b->along,b->across,g_smPath.off,g_smStopAt?(ms-g_smStopAt)/1000.0:0);}} if(!g_apCar){ stops++; if(tx)break; ApStart(CAR,PAD);} }
 printf("%d %.2f %.1f %d %d %d %d %d %.1f %.2f %d %d %.1f %.1f %.2f\n",seed,dist/1000,dist/tm_*3.6,hitcar,hitped,redrun,hard,slide,maxlat,sqrt(wlat2/tm_),stops,hitby,jk/dist*1000,halts/dist*1000,sqrt(offs/(offt+1))); if(getenv("DIAM"))printf("   warga rata-rata %.1f km/jam, berhenti/km %.1f\n",tsum/tcnt*3.6,nh/nd*1000); if(getenv("DIAM")&&H_n)for(int i=0;i<12&&H_n[i];i++)printf("   diam karena %s: %.0f s\n",H_n[i],H_t[i]); if(tx)printf("sisa jarak %.0f m, %.1f menit\n",hypotf(tx-EM[12],atof(av[9])-EM[13]),tm_/60); return 0; }
