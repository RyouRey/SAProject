#include "../src/limitadjustment.h"
#include <sys/mman.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <assert.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>
static uint8_t* B; bool g_patched; static void* mptr[22528]; static uint8_t* pools[5]; static uint8_t* poolv[5];
#include "../src/crash.cpp"
Config g_cfg;
void** ModelPtrs(int*c){*c=22528;return mptr;} const char* IdsKind(int){return "model";}
bool LimitsFull(void(*f)(const char*,int,int)){f("Objek transparan",1024,1024);return true;}
void Log(const char*f,...){va_list a;va_start(a,f);vprintf(f,a);puts("");va_end(a);} uintptr_t GameBase(){return (uintptr_t)B;}
void* GameSym(const char*n){const char*k[]={"_ZN6CPools11ms_pPedPoolE","_ZN6CPools15ms_pVehiclePoolE","_ZN6CPools14ms_pObjectPoolE","_ZN6CPools13ms_pDummyPoolE","_ZN6CPools16ms_pBuildingPoolE"};for(int i=0;i<5;i++)if(!strcmp(n,k[i]))return &poolv[i];return 0;}
#define STUB(n) bool n(uintptr_t){return 0;}
STUB(ExpandApply)STUB(ListsApply)STUB(WorldApply)STUB(VisualApply)STUB(DataApply)STUB(ScmApply)STUB(IdsApply)STUB(MapApply)STUB(SaveApply)STUB(ShadowsApply)STUB(FrameApply)STUB(ClockApply)STUB(FilesHook)
static uint8_t aInfo[32768*20]; static char files[32][48];
static void dirent_(int id,const char*n,const char*e,int img,int sect){char en[32]={0};strcpy(en+8,n);strcpy(en+8+strlen(n)+1,e);aInfo[id*20+7]=img;*(int*)(aInfo+id*20+12)=sect;la_setcd_note(aInfo+id*20,0,0,en,(uintptr_t)B+0x557B5C);}
static int aml; static struct sigaction amlOld; static void amlH(int s,siginfo_t*i,void*u){aml++;printf("AML handler %d\n",aml);fflush(stdout);if(amlOld.sa_flags&SA_SIGINFO)amlOld.sa_sigaction(s,i,u);}
static void run(const char*name,bool amlLate,void(*f)()){fflush(stdout);pid_t p=fork();if(!p){
  if(!amlLate){struct sigaction a={};a.sa_sigaction=amlH;a.sa_flags=SA_SIGINFO;sigaction(SIGSEGV,&a,&amlOld);}
  CrashApply((uintptr_t)B,"run"); if(amlLate){struct sigaction a={};a.sa_sigaction=amlH;a.sa_flags=SA_SIGINFO;sigaction(SIGSEGV,&a,&amlOld);CrashSecond();}
  stack_t ss={malloc(16384),0,16384};sigaltstack(&ss,0);
  dirent_(411,"infernus","dff",0,300);dirent_(20107,"infernus","txd",0,200);dirent_(5000,"rusak","DFF",1,10);dirent_(1337,"lamppost1","dff",0,4);
  f();_exit(0);}
 int st;waitpid(p,&st,0);printf("=== %s: sinyal %d\n",name,WIFSIGNALED(st)?WTERMSIG(st):-1);FILE*q=fopen("run/assetscrash.log","r");char l[600];while(q&&fgets(l,600,q))fputs(l,stdout);if(q)fclose(q);remove("run/assetscrash.log");}
static void fakeframes(uintptr_t reg,uint32_t a,uint32_t b){static uintptr_t fr[8];fr[0]=(uintptr_t)&fr[2];fr[1]=(uintptr_t)B+a;fr[2]=(uintptr_t)&fr[4];fr[3]=(uintptr_t)B+b;fr[4]=0;fr[5]=0;
 asm volatile("mov %0,%%r12\n mov %1,%%rbx\n mov %%rbx,%%rbp\n xor %%rax,%%rax\n movl $1,0x40(%%rax)\n"::"r"(reg),"r"((uintptr_t)fr):"r12","rbx","rax");}
int main(){mkdir("run",0755);FILE*f=fopen("/mnt/user-data/uploads/libGTASA.so","rb");static uint8_t tmp[0xD40000];fread(tmp,1,0x810e98,f);fseek(f,0x811958,0);fread(tmp+0x821958,1,0x6df39,f);fclose(f);f=fopen("run/libGTASA.so","wb");fwrite(tmp,1,sizeof tmp,f);fclose(f);
 int fd=open("run/libGTASA.so",O_RDWR);B=(uint8_t*)mmap(0,sizeof tmp,7,MAP_PRIVATE,fd,0);
 #define P(a,v) *(uintptr_t*)(B+a)=(uintptr_t)(v);
 P(0x840C38,B+0x391318)P(0x84DBD0,aInfo)P(0x84B5D0,files) strcpy(files[0],"TEXDB\\GTA3.IMG");strcpy(files[1],"MOD.IMG");
 static int used=600<<20,av=512<<20;P(0x851D80,&used)P(0x850408,&av)
 static int st[5]={2504,3176,544,96,96};for(int i=0;i<5;i++){struct V{uint8_t*o,*f;int s,n;};V*v=new V{(uint8_t*)calloc(100,st[i]),(uint8_t*)calloc(100,1),100,0};poolv[i]=(uint8_t*)v;}
 static uint8_t mi[3][0x80];mptr[411]=mi[0];mptr[1337]=mi[1];mptr[5000]=mi[2];*(int16_t*)(mi[0]+0x24)=107;*(int16_t*)(mi[1]+0x24)=-1;*(int16_t*)(mi[2]+0x24)=107;
 struct V{uint8_t*o,*f;int s,n;};static V tx={(uint8_t*)calloc(200,64),(uint8_t*)calloc(200,1),200,0};strcpy((char*)tx.o+107*64+16,"infernus");static V*txp=&tx;P(0x8514E8,&txp)
 static const char*tn="lampu_jalan_rusak";static uint8_t ent[10*31];for(int i=0;i<10;i++)memcpy(ent+i*31,&tn,8);static uint8_t db[0x200];*(uint32_t*)(db+0x24)=10;*(uint8_t**)(db+0x28)=ent;static uint8_t*dbs[1]={db};static struct{uint32_t c,n;uint8_t**p;}ld={4,1,dbs};P(0x850EE8,&ld)
 static uint8_t*obj=((V*)poolv[2])->o+7*544;*(int16_t*)(obj+0x32)=1337;
 run("sedang memuat model rusak",false,[]{static uint32_t h[8]={0x10,99999,0x1803FFFF,1};Convert_Hook((uint8_t*)h,411,0);h[0]=0x16;h[1]=100;Convert_Hook((uint8_t*)h,20107,0);h[0]=0x7a6c;Loaded b;Begin((uint8_t*)h,5000,false,&b);fakeframes(0,0x4d0600,0x395394);});
 run("menggambar objek, AML belakangan",true,[]{Loaded b;static uint32_t h[8]={0x10,999,0x0C02FFFF,1};Convert_Hook((uint8_t*)h,1337,0);fakeframes((uintptr_t)obj+0,0x4f5300,0x4d8f70);});
 run("texture",false,[]{s_texDb=db;s_texIndex=3;s_texTid=Tid();fakeframes((uintptr_t)ent+62,0x285900,0x285e00);});
 run("abort tanpa aset",false,[]{abort();});
 run("stack rusak",false,[]{asm volatile("mov $0x1234567,%%rbp\n xor %%rax,%%rax\n mov %%rax,%%rsp\n jmp *%%rax"::: "rax");});
}
