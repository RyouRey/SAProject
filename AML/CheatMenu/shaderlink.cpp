// CheatMenu - tab Shader: atur SA Core Patch (libSACorePatch.so) lewat API pengaturannya (API v4, SA Core Patch 1.24+).
// Tidak butuh SA Core Patch: kalau tidak ada, tab Shader hanya menampilkan pesan.
#include "ui.h"
#include "SACorePatch.h"
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

void CmLog(const char* fmt, ...);
void* CmLibHandle(const char* lib);   // main.cpp: aml->GetLibHandle

static const SACorePatchAPI* g_api = nullptr;   // v4
static int g_state = 0;                          // 0 tidak ada, 1 versi lama, 2 siap
static double g_lastTry = -100;

static double NowS() { timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec + ts.tv_nsec * 1e-9; }

static void Find(bool force)
{
    if (g_state == 2) return;
    double now = NowS();
    if (!force && now - g_lastTry < 5.0) return;
    g_lastTry = now;
    typedef const SACorePatchAPI* (*GetFn)(int);
    GetFn fn = nullptr;
    void* h = dlopen("libSACorePatch.so", RTLD_NOW | RTLD_NOLOAD);
    if (h) fn = (GetFn)dlsym(h, "SACorePatch_GetAPI");
    if (!fn) { h = CmLibHandle("libSACorePatch.so"); if (h) fn = (GetFn)dlsym(h, "SACorePatch_GetAPI"); }
    if (!fn) fn = (GetFn)dlsym(RTLD_DEFAULT, "SACorePatch_GetAPI");
    int old = g_state;
    if (!fn) g_state = 0;
    else if ((g_api = fn(4)) && g_api->GetSettingCount) g_state = 2;
    else { g_api = nullptr; g_state = fn(3) || fn(2) || fn(1) ? 1 : 0; }
    if (g_state != old || force)
        CmLog("[Shader] SA Core Patch: %s", g_state == 2 ? g_api->GetVersionString() : g_state == 1 ? "versi lama (tanpa API pengaturan)" : "tidak ditemukan");
}

int Backend_ShaderStatus(char* msg, int n)
{
    Find(false);
    if (g_state == 2) snprintf(msg, n, "SA Core Patch %s terhubung - %d pengaturan.", g_api->GetVersionString(), g_api->GetSettingCount());
    else if (g_state == 1) snprintf(msg, n, "SA Core Patch terpasang tapi versi lama. Butuh 1.24 atau lebih baru.");
    else snprintf(msg, n, "SA Core Patch (libSACorePatch.so) tidak ditemukan.");
    return g_state;
}

int Backend_ShaderCount()
{
    if (g_state != 2) return 0;
    int n = g_api->GetSettingCount();
    return n > C_SH_MAX ? C_SH_MAX : n;
}

bool Backend_ShaderInfo(int idx, ShaderSettingInfo* out)
{
    if (g_state != 2 || idx < 0 || idx >= Backend_ShaderCount()) return false;
    const SACP_Setting* s = g_api->GetSetting(idx);
    if (!s) return false;
    out->group = s->group; out->label = s->label; out->unit = s->unit ? s->unit : "";
    out->type = s->type; out->minv = s->minValue; out->maxv = s->maxValue; out->step = s->step;
    out->def = s->defaultValue; out->value = g_api->GetSettingValue(idx);
    out->restart = (s->flags & SACP_SETTING_RESTART) != 0;
    return true;
}

bool ShaderLink_Available(int id)
{
    if (id == C_SH_RETRY) return true;
    Find(false);
    if (g_state != 2) return false;
    if (IsShaderSetting(id)) return id - C_SH < Backend_ShaderCount();
    return id == C_SH_SAVE || id == C_SH_RESET;
}

bool ShaderLink_Toggle(int id)
{
    ShaderSettingInfo inf;
    return IsShaderSetting(id) && Backend_ShaderInfo(id - C_SH, &inf) && inf.value >= 0.5f;
}

// thread game
void ShaderLink_Exec(int id, int val)
{
    if (id == C_SH_RETRY) {
        Find(true);
        UI_Toast(g_state == 2 ? "SA Core Patch terhubung" : g_state == 1 ? "SA Core Patch versi lama (butuh 1.24+)" : "SA Core Patch tidak ditemukan");
        return;
    }
    if (g_state != 2) return;
    if (IsShaderSetting(id)) {
        g_api->SetSettingValue(id - C_SH, BitsFloat(val));
        return;
    }
    if (id == C_SH_SAVE) {
        g_api->SaveSettings();
        UI_Toast("Disimpan ke SACorePatch.ini");
        CmLog("[Shader] pengaturan disimpan ke SACorePatch.ini");
        return;
    }
    if (id == C_SH_RESET) {   // val = indeks kelompok (urutan pertama muncul, sama dengan UI)
        const char* groups[16]; int ng = 0, n = Backend_ShaderCount(), done = 0;
        for (int i = 0; i < n; i++) {
            const SACP_Setting* s = g_api->GetSetting(i);
            bool seen = false;
            for (int g = 0; g < ng; g++) if (!strcmp(groups[g], s->group)) seen = true;
            if (!seen && ng < 16) groups[ng++] = s->group;
        }
        if (val < 0 || val >= ng) return;
        for (int i = 0; i < n; i++) {
            const SACP_Setting* s = g_api->GetSetting(i);
            if (!strcmp(s->group, groups[val])) { g_api->SetSettingValue(i, s->defaultValue); done++; }
        }
        UI_Toast("%s: %d nilai bawaan (belum disimpan)", groups[val], done);
    }
}
