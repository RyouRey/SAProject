#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#define LOGI(...) (printf(__VA_ARGS__),puts(""))
#define LOGW LOGI
enum{V_K};typedef union{float f;uint32_t u;}FpVal; static FpVal fpv[1]; static volatile FpVal* g_fp=fpv; static bool g_fpTick=true; static uint8_t* g_scSpace;
#include "core.inc"
static float acc;
void frame(uint8_t* scr, uint8_t* mainb, float fps){ // sama dengan FpUpdate
  float k=30/fps; fpv[0].f=k; acc+=k; g_fpTick=k>0.9f||acc>=0.999f; if(g_fpTick) acc = k>0.9f?0: fmodf(acc,1.0f)>0.998f?0:acc-1;
  static uint8_t* node[8]; node[3]=scr; static uint8_t* head; head=(uint8_t*)node; g_scActive=&head; g_scSpace=mainb; ScFrame(); }
