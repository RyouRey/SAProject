#include "../src/limitadjustment.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <assert.h>
#include <vector>
#include <sys/mman.h>
bool SafeRead(void*d,const void*s,size_t n){memcpy(d,s,n);return 1;} bool g_patched; static uint8_t*B; static std::vector<uint8_t> O;
static void* dl(const char*n){uint32_t c=*(uint32_t*)(B+0x194);for(uint32_t i=0;i<c;i++){uint8_t*s=B+0x25890+i*24;if(!strcmp((char*)B+0xa5fd8+*(uint32_t*)s,n)&&*(uint64_t*)(s+8))return B+*(uint64_t*)(s+8);}return 0;}
static void nop_(void*){} void* GameSym(const char*n){if(strstr(n,"CAnimBlendHierarchyC1"))return (void*)nop_;return dl(n);} uintptr_t GameBase(){return (uintptr_t)B;} bool GameLayoutOk(){return 1;}
void Log(const char*f,...){va_list a;va_start(a,f);vprintf(f,a);puts("");}
int main(){FILE*f=fopen("/mnt/user-data/uploads/libGTASA.so","rb");fseek(f,0,2);O.resize(ftell(f));rewind(f);fread(O.data(),1,O.size(),f);
 B=(uint8_t*)mmap(0,0xD40000,3,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);memcpy(B,&O[0],0x810e98);memcpy(B+0x821958,&O[0x811958],0x6df39);
 uint64_t ph=*(uint64_t*)&O[32],dyn=0;int n=*(uint16_t*)&O[56];for(int i=0;i<n;i++){uint8_t*p=&O[ph+i*56];if(*(uint32_t*)p==2)dyn=*(uint64_t*)(p+8);}
 uint64_t t[64]={};uint64_t jm=0,js=0,ra=0,rs=0;for(uint64_t*d=(uint64_t*)&O[dyn];d[0];d+=2){if(d[0]==23)jm=d[1];if(d[0]==2)js=d[1];if(d[0]==7)ra=d[1];if(d[0]==8)rs=d[1];}
 int k=0;auto go=[&](uint64_t a,uint64_t s){for(uint64_t i=0;i<s;i+=24){uint64_t*r=(uint64_t*)(B+a+i);uint32_t ty=r[1];uint64_t v=0;if(ty==1027)v=r[2];else if(ty==1025||ty==1026||ty==257){v=*(uint64_t*)(B+0x25890+(r[1]>>32)*24+8);if(!v)continue;v+=r[2];}else continue;*(uint64_t*)(B+r[0])=(uint64_t)B+v;k++;}};
 go(ra,rs);go(jm,js);printf("%d relokasi\n",k);
 PatchesApply((uintptr_t)B);CrashApply((uintptr_t)B,"run");puts("selesai");}
