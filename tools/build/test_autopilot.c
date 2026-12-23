// Uji mobil jalan sendiri (FixPatch AP1) di PC: gcc -O1 test_autopilot.c -o t -lm && NODES=folder/Paths ./t 0.8333   (angka = 50/fps)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdarg.h>
#include <math.h>
#define LOGI(...) (printf("   [%6.1f s] ", *g_qkMs/1000.0), printf(__VA_ARGS__), puts(""))
#define LOGW LOGI
static uintptr_t g_base; static char *g_phMenu; static uint32_t ms, *g_qkMs=&ms; static int area,*g_qkArea=&area; static bool cut,*g_sbCut=&cut,u1,u2,*g_phUser=&u1,*g_phCode=&u2; static float ts=1.0f,*g_sbStep=&ts;
static int g_ok,g_skip; static void (*o_FpTimer)(void); static void (*g_apFrame)(void); static void** g_mgPool;
static char *PED; static char* fped(int i){(void)i;return PED;} static char*(*g_lzPed)(int)=fped;
static char PAD[0x200]; static char* gp(int i){(void)i;return PAD;} static char*(*g_GetPadS)(int)=gp;
static void help(const char*k,uint16_t*t,bool a,bool b,bool c,uint32_t d){(void)k;(void)a;(void)b;(void)c;(void)d; printf("   [%6.1f s] PESAN: ",ms/1000.0); for(;*t;t++)putchar(*t); puts("");} static void (*g_SetHelpS)(const char*,uint16_t*,bool,bool,bool,uint32_t)=help;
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
static float M[16]; static bool gas,horn,wall,red; static int loads; static uint32_t t0;
static void need(char*p,float a,float b,float c,float d){(void)a;(void)b;(void)c;(void)d; *(bool*)(p+0x4C90)=true; loads++; t0=ms;}
static bool loaded(char*p,float a,float b,float c,float d){(void)p;(void)a;(void)b;(void)c;(void)d;return ms-t0>2000;}
static bool ihorn(char*p,bool b){(void)p;(void)b;return horn;} static int16_t igas(char*p){(void)p;return gas?255:0;} static int16_t zero(char*p){(void)p;return 0;} static int16_t tilt(char*p){(void)p;return 18+rand()%9;} static bool noexit(char*p){(void)p;return false;}
static uint16_t linkid(ApNode a,ApNode b){ const char*n=ApNodeAt(P,a); for(int i=0;n&&i<ApLinks(n);i++){ApNode q;int l; if(ApNeighbour(P,a,n,i,&q,&l)&&ApSame(q,b))return (*(uint16_t**)(P+0x1B48+a.region*8))[*(int16_t*)(n+0x18)+i];} return 0xFFFF; }
static void setlink(void){ ApNode a=*(ApNode*)(CAR+0x4C0),b=*(ApNode*)(CAR+0x4C4); const uint16_t l=linkid(a,b); *(uint16_t*)(CAR+0x4D8)=*(uint16_t*)(CAR+0x4D4); *(uint16_t*)(CAR+0x4D4)=*(uint16_t*)(CAR+0x4D6)=l; CAR[0x4E5]=CAR[0x4E6]=a.region<b.region||(a.region==b.region&&a.index<b.index)?-1:1; }
static int8_t none[1]={-128}; static char slot[0xC68]; static void *pool0[3]={slot,none,(void*)1},*pool1=pool0; static float BOX[6]={-1,-2.4f,-0.7f,1,2.4f,0.8f},dry; static const float* col(const char*c){(void)c;return BOX;} static uint8_t green(void){return 0;}
static void join(char*c){ ApNode n=ApNearest(P,M[12],M[13]),b={0xFFFF,0}; float best=-1e9; const char*a=ApNodeAt(P,n); for(int i=0;i<ApLinks(a);i++){ApNode q;int l;ApNeighbour(P,n,a,i,&q,&l);const char*z=ApNodeAt(P,q); if(!z)continue; float d=(ApNodeX(z)-ApNodeX(a))*M[4]+(ApNodeY(z)-ApNodeY(a))*M[5]; if(d>best){best=d;b=q;}} *(ApNode*)(c+0x4C0)=n; *(ApNode*)(c+0x4C4)=b; *(int16_t*)(c+0x548)=0; setlink(); }
static void towards(float x,float y,float sp){ float dx=x-M[12],dy=y-M[13],l=hypotf(dx,dy); float*v=(float*)(CAR+0x68); if(l<0.01f||wall)sp=0; if(sp){M[4]=dx/l;M[5]=dy/l;} v[0]=M[4]*sp; v[1]=M[5]*sp; M[12]+=v[0]*ts; M[13]+=v[1]*ts; }
static void steer(char*c){ int8_t*mi=(int8_t*)(c+0x4EA),*act=(int8_t*)(c+0x4EB); ApNode*o=(ApNode*)(c+0x4C0),*n=(ApNode*)(c+0x4C4),*L=(ApNode*)(c+0x528); int16_t*k=(int16_t*)(c+0x548); float sp=*(uint8_t*)(c+0x500)**(float*)(c+0x504)/60;
 if(*act){ if(ms>*(uint32_t*)(c+0x4EC)){*act=0; if(rand()%2)wall=false;} float*v=(float*)(c+0x68); v[0]=v[1]=0; return; }
 if(red){*(uint32_t*)(c+0x4DC)=ms; float*v=(float*)(c+0x68); v[0]=v[1]=0; return;}
 if(*mi==9){ towards(*(float*)(c+0x51C),*(float*)(c+0x520),sp); return; }
 const char*a=ApNodeAt(P,*o); if(hypotf(ApNodeX(a)-M[12],ApNodeY(a)-M[13])<6){
   if(*mi==8){ if(*k<1){*mi=9;return;} ApNode x=L[0]; bool adj=false; const char*q=ApNodeAt(P,*n); for(int i=0;i<ApLinks(q);i++){ApNode z;int l;ApNeighbour(P,*n,q,i,&z,&l); adj|=ApSame(z,x);} if(!adj){printf("GAGAL: titik tidak bersambung (game akan macet di loop)\n");exit(1);} *o=*n;*n=x;(*k)--; memmove(L,L+1,*k*4); }
   else { const char*q=ApNodeAt(P,*n); ApNode z=*o;int l; for(int t=0;t<20;t++){ApNeighbour(P,*n,q,rand()%ApLinks(q),&z,&l); if(!ApSame(z,*o)&&ApNodeAt(P,z))break;} *o=*n;*n=z; }
   *(int8_t*)(c+0x501)=(uint8_t)ApNodeAt(P,*n)[0x21]>>4&3; setlink(); a=ApNodeAt(P,*o);}
 towards(ApNodeX(a),ApNodeY(a),sp); }
static char RAD[0x30*10]; static char* radp=RAD; static char MENU[0x100];
static void mark(float x,float y){ static int g=5; if(x>1e8f){*(int*)(MENU+0x68)=0;return;} g++; char*t=RAD+0x30*3; *(uint16_t*)(t+0x14)=g; t[0x29]=2; *(float*)(t+8)=x;*(float*)(t+12)=y; *(int*)(MENU+0x68)=g<<16|3; }
static void nop(char*a,uint8_t b){(void)b; if(*(float*)(a+0x60C)>0.3f){float*v=(float*)(a+0x68);v[0]*=powf(0.95f,ts);v[1]*=powf(0.95f,ts);M[12]+=v[0]*ts;M[13]+=v[1]*ts;}}
static void frame(void){ ms+=(uint32_t)(20*ts+0.5f); ApFrame(); if(CAR){h_ApCar(CAR,0);} }
static void run(float sec){ for(uint32_t e=ms+(uint32_t)(sec*1000);ms<e;) frame(); }
static void newcar(float x,float y){ free(CAR); CAR=calloc(1,0xC00); *(float**)(CAR+0x18)=M; memset(M,0,sizeof M); M[0]=1;M[5]=1;M[10]=1;M[12]=x;M[13]=y; *(char**)(CAR+0x5A0)=PED; *(float*)(CAR+0xB0)=1600; static char hand[0xE0]; *(char**)(CAR+0x4A8)=hand; *(float*)(hand+0x28)=0.65f; *(float*)(hand+0x7C)=0.0044f; *(float*)(hand+0x94)=0.0034f; }
static void hold(void){ horn=true; run(5.3f); horn=false; run(0.1f);} 
#define CEK(c,t) do{ if(!(c)){printf("GAGAL: %s\n",t);exit(1);} printf("ok: %s\n",t);}while(0)
int main(int ac,char**av){ if(ac>1)ts=atof(av[1]); for(int r=0;r<64;r++)load(r); PED=calloc(1,0xA00); g_phMenu=MENU; g_base=(uintptr_t)&radp-0x84C7D0; g_apPaths=P; g_apSteer=steer;g_apJoin=join;g_apNeed=need;g_apLoaded=loaded;g_apHorn=ihorn;g_apGasIn=igas;g_apBrakeIn=zero;g_apHandIn=zero;g_apSteerIn=tilt;g_apExitIn=noexit;g_smCars=g_mgPool=(void**)&pool1;g_smCol=col;g_smLight1=g_smLight2=green;g_smWet=&dry;o_ApCar=nop;
 newcar(2495,-1670); horn=true; run(4.5f); CEK(!g_apCar,"4,5 detik belum menyala"); horn=false; run(.2f); hold(); CEK(g_apCar,"5 detik menyala (keliling)"); run(60); CEK(g_apCar&&!g_apGo&&!loads,"keliling 1 menit tanpa memuat seluruh jalur"); gas=true; run(.1f); CEK(!g_apCar,"gas = kendali kembali"); 
 newcar(2495,-1670); mark(-2030,150); gas=true; hold(); run(1); CEK(g_apCar,"gas yang sudah ditekan sejak awal tidak membatalkan"); gas=false; run(3); CEK(g_apGo&&g_apTotal>300,"rute ke San Fierro dihitung"); uint32_t s=ms; while(g_apCar&&ms-s<3000000)frame(); CEK(hypotf(M[12]+2030,M[13]-150)<60,"tiba di tanda"); printf("   lama %.0f menit\n",(ms-s)/60000.0); CEK(!*(bool*)(P+0x4C90),"permintaan jalur dikembalikan");
 newcar(2495,-1670); mark(1960,-2180); hold(); run(20); mark(1000,-900); run(5); CEK(g_apTo[0]==1000,"tanda dipindah = tujuan baru"); s=ms; while(g_apCar&&ms-s<1500000)frame(); CEK(hypotf(M[12]-1000,M[13]+900)<75,(printf("   jarak %.0f m\n",hypotf(M[12]-1000,M[13]+900)),"tiba di tujuan baru"));
 newcar(2495,-1670); mark(1960,-2180); hold(); run(20); mark(1e9f,0); run(20); CEK(g_apCar&&!g_apGo,"tanda dihapus = keliling"); mark(1000,-900); run(5); CEK(g_apGo,"tanda baru = menuju ke sana"); M[12]+=150; M[13]+=90; s=ms; while(g_apCar&&ms-s<1500000)frame(); CEK(hypotf(M[12]-1000,M[13]+900)<75,"terlempar dari jalan, tetap tiba");
 newcar(2495,-1670); mark(1000,-900); hold(); run(20); red=true; run(40); CEK(g_apCar&&g_apTries==0,"lampu merah lama tidak dianggap nyangkut"); red=false; wall=true; run(12); s=ms; while(g_apCar&&ms-s<1500000)frame(); CEK(hypotf(M[12]-1000,M[13]+900)<75,"nyangkut, mundur, lanjut, tiba");
 newcar(2495,-1670); mark(1e9f,0); hold(); s=ms; while(g_apCar&&ms-s<200000){wall=true;frame();} CEK(!g_apCar,"nyangkut total = menyerah"); wall=false;
 newcar(2495,-1670); mark(1000,-900); hold(); run(10); char*old=CAR; CAR=NULL; free(old); run(1); CEK(!g_apCar&&!g_apRoute&&!*(bool*)(P+0x4C90),"kendaraannya hilang"); 
 newcar(-1500,-2990); mark(1e9f,0); hold(); run(1); printf("LULUS\n"); return 0; }
