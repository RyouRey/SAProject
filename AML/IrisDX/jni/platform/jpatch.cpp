// jpatch.cpp - lihat jpatch.h
#include "platform/jpatch.h"
#include "platform/hook.h"
#include "platform/iris.h"
#include "platform/log.h"
#include "platform/mem.h"
#include "platform/plat.h"
#include "platform/util.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

namespace iris::jpatch {

namespace {

// kunci JPatch.ini yang mengubah render, shader, lampu, kamera, render target, langit, bayangan, atau pantulan game.
// Bawaan JPatch untuk semuanya 1.
const char* const kKeys[] =
{
    "NoShaderTextureBias", "FixFogWall", "FixPedSpecInShaders", "FixEntityFadeOut",
    "DirectionalSunLight", "VehicleSunGlare", "BiggerLightsCountOutside",
    "FixNearClippingIssues", "CompletelyClearCameraBuffer", "OptimizeRenderTargetMemory",
    "FixRenderTargetDeleteCulling", "IncreasedRenderBuffer", "OptimizeFrameOverlap", "FixVehicleAlphaDepth",
    "PCHudColors", "FixSkyMultitude", "FallingStarColor",
    "FixClassicCJShadow", "FixVehicleShadows", "BiggerCarShadowsDistance", "DrawCarShadowsClassicAtDist",
    "RealTimeShadowsOnObjects", "FixRealTimeShadows", "DrawShadowsOnAllSurfaces", "MoveShadowsToTheGround",
    "BuffStaticShadowsCount",
    "BiggerMirrorsQuality", "DoubleReflectionsRenderSize", "FixReflectionsCenter", "FixSkippedBuildingReflection",
    "Re3_WetRoadsReflections",
};
const int kN = IRIS_COUNTOF(kKeys);

bool s_Loaded = false;
bool s_Ini = false;
int  s_Val[kN];

// "Kunci = nilai" di mana pun (bagian diabaikan, nama harus utuh); -1 kalau tidak ada
int IniValue(const char* text, const char* key)
{
    size_t kl = strlen(key);
    int result = -1;
    for(const char* p = text; p && *p; )
    {
        while(*p == ' ' || *p == '\t') ++p;
        if(!strncasecmp(p, key, kl))
        {
            const char* q = p + kl;
            while(*q == ' ' || *q == '\t') ++q;
            if(*q == '=')
            {
                ++q;
                while(*q == ' ' || *q == '\t') ++q;
                char v[8] = "";
                size_t n = 0;
                while(n < sizeof(v) - 1 && q[n] && !isspace((unsigned char)q[n]) && q[n] != ';' && q[n] != '#') { v[n] = q[n]; ++n; }
                v[n] = 0;
                result = (!strcmp(v, "1") || !strcasecmp(v, "true") || !strcasecmp(v, "yes") || !strcasecmp(v, "on")) ? 1 : 0;
            }
        }
        p = strchr(p, '\n');
        if(p) ++p;
    }
    return result;      // yang terakhir dipakai
}

char* ReadSmall(const char* path)
{
    FILE* f = fopen(path, "rb");
    if(!f) return nullptr;
    char* buf = (char*)malloc(256 * 1024 + 1);
    size_t n = fread(buf, 1, 256 * 1024, f);
    fclose(f);
    buf[n] = 0;
    return buf;
}

void LogOverwritten(const mem::Record& r, void*)
{
    Log("[jpatch] tulisan IrisDX di 0x%llx (%u byte, %s) sudah ditimpa mod lain", (unsigned long long)r.addr,
        (unsigned)r.len, r.owner);
}

} // namespace

void InitFromText(bool loaded, const char* text)
{
    s_Loaded = loaded;
    s_Ini = text != nullptr;
    for(int i = 0; i < kN; ++i)
    {
        int v = text ? IniValue(text, kKeys[i]) : -1;
        s_Val[i] = v < 0 ? 1 : v;
    }
}

void Init(const char* iniPath)
{
    bool loaded = plat::LibHandle("libJPatch64.so") != nullptr;
    char* text = ReadSmall(iniPath);
    InitFromText(loaded, text);
    free(text);
}

bool Loaded()   { return s_Loaded; }
bool IniFound() { return s_Ini; }

int Value(const char* key)
{
    for(int i = 0; i < kN; ++i) if(!strcasecmp(kKeys[i], key)) return s_Val[i];
    return -1;
}

int KeyCount() { return kN; }
const char* KeyName(int i) { return (i >= 0 && i < kN) ? kKeys[i] : ""; }

void Report()
{
    if(!s_Loaded) { Log("[jpatch] libJPatch64.so tidak dimuat"); return; }
    SB off;
    for(int i = 0; i < kN; ++i) if(!s_Val[i]) off.fmt("%s%s", off.len ? ", " : "", kKeys[i]);
    Log("[jpatch] dimuat; JPatch.ini %s; kunci render yang dimatikan: %s", s_Ini ? "terbaca" : "tidak ada (nilai bawaan)",
        off.len ? off.c_str() : "tidak ada");
    int prior = 0;
    for(int i = 0; i < hook::Count(); ++i) prior += hook::At(i)->prior[0] != 0;
    int over = mem::CountOverwritten(LogOverwritten);
    Log("[jpatch] hook IrisDX: %d (%d gagal, %d berantai dengan mod lain); tulisan IrisDX ditimpa mod lain: %d",
        hook::Count(), hook::CountFailed(), prior, over);
}

} // namespace iris::jpatch
