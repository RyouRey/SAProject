// gpuprof.cpp - lihat gpuprof.h
#include "core/gpuprof.h"
#include "core/frame.h"
#include "core/pass.h"
#include "platform/gl.h"
#include "platform/log.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

namespace iris::gpuprof {

namespace {
const double kSampleSec = 5.0, kPairSec = 2.0;

struct Seg { char name[64]; int flags; };
Seg  s_Seg[MAX_SEG];
int  s_NSeg = 1;                        // 0 = dunia
int  s_Refl = -1, s_GamePost = -1;
int  s_Mode;

struct Abl { char name[64]; AblateFn fn; bool na; double w, wBase, s, sBase; int wn, sn; };
Abl  s_Abl[MAX_ABLATE];
int  s_NAbl;

double (*s_Now)();
void   (*s_Finish)();

// thread render
int    s_Stack[8], s_Depth, s_Cur;
bool   s_Sampling, s_SampleDone;
double s_SampleNext, s_Mark, s_DrainMs;
double s_FrGpu[MAX_SEG], s_FrWall[MAX_SEG]; int s_OccNow[MAX_SEG];
double s_SegGpu[MAX_SEG], s_SegWall[MAX_SEG], s_OccSum[MAX_SEG]; int s_SampleN; double s_DrainSum;
int    s_FrameKind;                     // 0 bukan sampel, 1 sampel biasa, 2 sampel tanpa fitur
int    s_PairStage;                     // 1 = frame biasa pasangan diukur, 2 = frame tanpa fitur berikutnya
int    s_AblCur = -1, s_AblVar = -1, s_AblNext, s_Pairs, s_PairsW;
double s_PairBase;
int    s_AblOnN, s_AblOffN;

double NowMsReal() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
void   FinishReal() { gl.glFinish(); }
double NowMs() { return s_Now ? s_Now() : NowMsReal(); }
void   Finish() { if(s_Finish) s_Finish(); else FinishReal(); }

void Copy(char* dst, const char* src) { snprintf(dst, 64, "%s", src ? src : "?"); }

double Shading(const double* fr)
{
    double t = 0.0;
    for(int k = 0; k < s_NSeg; ++k) if(k == WORLD || (s_Seg[k].flags & SHADING)) t += fr[k];
    return t;
}

// batas efek di frame sampel: kerja efek yang sedang berjalan diselesaikan GPU, waktunya dicatat ke efek itu
void Close()
{
    const double t0 = NowMs();
    Finish();
    const double t1 = NowMs();
    if(s_Cur >= 0 && s_Cur < s_NSeg) { s_FrGpu[s_Cur] += t1 - t0; s_FrWall[s_Cur] += t1 - s_Mark; }
    s_Mark = t1;
}

void Transition(int seg)
{
    if(seg == s_Cur) return;
    if(s_Sampling) Close();
    s_Cur = seg;
    if(s_Sampling) ++s_OccNow[seg];
}

void ProfPass(uint64_t v)
{
    const int seg = (int)(int64_t)v;
    if(seg >= 0) Begin(seg); else End();
}

bool AblCall(int v, bool on)
{
    on ? ++s_AblOnN : ++s_AblOffN;
    return s_Abl[v].fn(on);
}

void AblRelease()
{
    if(s_AblCur >= 0) { AblCall(s_AblCur, false); s_AblCur = -1; }
}

// fitur berikutnya yang sedang dipakai (bergiliran); -1 kalau tidak ada
int AblPick()
{
    for(int t = 0; t < s_NAbl; ++t)
    {
        const int v = s_AblNext;
        s_AblNext = (v + 1) % s_NAbl;
        if(AblCall(v, true)) { s_Abl[v].na = false; return v; }
        AblCall(v, false);
        s_Abl[v].na = true;
    }
    return -1;
}

void BeginSample(int kind)
{
    memset(s_FrGpu, 0, sizeof(s_FrGpu)); memset(s_FrWall, 0, sizeof(s_FrWall)); memset(s_OccNow, 0, sizeof(s_OccNow));
    const double t0 = NowMs();
    Finish();
    s_Mark = NowMs();
    s_DrainMs = s_Mark - t0;
    s_Sampling = true; s_FrameKind = kind;
    s_OccNow[WORLD] = 1;
}

// thread game
void OnScene(const game::events::Info& i, void*)
{
    if(s_Mode < 1 || s_Refl < 0 || i.sceneDepth != 1 || i.sceneArg) return;   // pantulan lingkungan (env map kendaraan)
    if(i.event == game::events::SCENE_BEFORE) EmitBegin(s_Refl); else EmitEnd();
}

void OnPost(const game::events::Info&, void*) { if(s_Mode >= 1) EmitBegin(s_GamePost); }   // sisa frame sampai swap

void LogAblation()
{
    int idx[MAX_ABLATE], m = 0;
    for(int v = 0; v < s_NAbl; ++v) if(s_Abl[v].wn > 0 || s_Abl[v].sn > 0) idx[m++] = v;
    double base = 0.0, baseN = 0.0;
    for(int v = 0; v < s_NAbl; ++v) { base += s_Abl[v].wBase; baseN += s_Abl[v].wn; }
    auto cost = [](int v) { return s_Abl[v].wn > 0 ? s_Abl[v].w / s_Abl[v].wn : -1e30; };
    for(int i = 1; i < m; ++i) { int x = idx[i], j = i - 1; while(j >= 0 && cost(idx[j]) < cost(x)) { idx[j + 1] = idx[j]; --j; } idx[j + 1] = x; }
    char buf[1400];
    int o = snprintf(buf, sizeof(buf), "[GPU] rincian dunia (GpuTimer=2; frame biasa vs frame berikutnya tanpa satu fitur, %d pasang, sesi %d): shading ",
                     s_PairsW, s_Pairs);
    o += baseN > 0 ? snprintf(buf + o, sizeof(buf) - (size_t)o, "%.2f ms/frame (dunia + cahaya deferred)", base / baseN)
                   : snprintf(buf + o, sizeof(buf) - (size_t)o, "-");
    for(int i = 0; i < m && o < (int)sizeof(buf) - 160; ++i)
    {
        const Abl& a = s_Abl[idx[i]];
        if(a.wn > 0)
        {
            const double c = a.w / a.wn, b = a.wBase / a.wn;
            o += snprintf(buf + o, sizeof(buf) - (size_t)o, " | %s %.2f ms (%.0f%% shading, %dx; sesi %.2f ms, %dx)", a.name, c,
                          b > 0.0 ? c / b * 100.0 : 0.0, a.wn, a.s / a.sn, a.sn);
        }
        else o += snprintf(buf + o, sizeof(buf) - (size_t)o, " | %s - (sesi %.2f ms, %dx)", a.name, a.s / a.sn, a.sn);
    }
    bool first = true;
    for(int v = 0; v < s_NAbl && o < (int)sizeof(buf) - 80; ++v)
        if(s_Abl[v].na && s_Abl[v].wn == 0)
        {
            o += snprintf(buf + o, sizeof(buf) - (size_t)o, "%s%s", first ? " | tidak dipakai saat ini: " : ", ", s_Abl[v].name);
            first = false;
        }
    Log("%s", buf);
}
} // namespace

int Segment(const char* name, int flags)
{
    if(!name) return -1;
    for(int k = 0; k < s_NSeg; ++k) if(!strcmp(s_Seg[k].name, name)) return k;
    if(s_NSeg >= MAX_SEG) return -1;
    Copy(s_Seg[s_NSeg].name, name);
    s_Seg[s_NSeg].flags = flags;
    return s_NSeg++;
}

const char* Name(int seg) { return seg >= 0 && seg < s_NSeg ? s_Seg[seg].name : "?"; }

bool Begin(int seg)
{
    if(seg < 0 || seg >= s_NSeg || s_Depth >= 8) return false;
    s_Stack[s_Depth++] = seg;
    Transition(seg);
    return true;
}

void Swap(int seg)
{
    if(seg < 0 || seg >= s_NSeg || s_Depth < 1) return;
    s_Stack[s_Depth - 1] = seg;
    Transition(seg);
}

void End()
{
    if(s_Depth < 1) return;
    if(s_Depth > 1) --s_Depth;
    Transition(s_Stack[s_Depth - 1]);
}

void EmitBegin(int seg) { if(s_Mode >= 1 && seg >= 0) pass::EmitRaw(ProfPass, (uint64_t)(int64_t)seg); }
void EmitEnd()          { if(s_Mode >= 1) pass::EmitRaw(ProfPass, (uint64_t)(int64_t)-1); }

void AddAblation(const char* name, AblateFn fn)
{
    if(!fn || s_NAbl >= MAX_ABLATE) return;
    for(int v = 0; v < s_NAbl; ++v) if(s_Abl[v].fn == fn) return;
    Abl& a = s_Abl[s_NAbl++];
    memset(&a, 0, sizeof(a));
    Copy(a.name, name);
    a.fn = fn;
}

void Init()
{
    Copy(s_Seg[WORLD].name, "dunia (geometri, shader fisika, langit, air)");
    s_Seg[WORLD].flags = SHADING;
    s_Refl = Segment("pantulan game (env map)", PASSES);
    s_GamePost = Segment("post-effect game & HUD");
    frame::On(game::events::SCENE_BEFORE, OnScene);
    frame::On(game::events::SCENE_AFTER, OnScene);
    frame::On(game::events::POST_BEFORE, OnPost);
}

void SetMode(int mode) { s_Mode = mode < 0 ? 0 : mode > 2 ? 2 : mode; }
int  Mode() { return s_Mode; }

void FrameEnd()
{
    if(!s_Sampling) { AblRelease(); s_PairStage = 0; return; }
    Close();
    AblRelease();                                             // sesudah glFinish: kerja frame ini sudah selesai
    if(s_FrameKind == 2)
    {
        Abl& a = s_Abl[s_AblVar];
        const double d = s_PairBase - Shading(s_FrGpu);
        a.w += d; a.wBase += s_PairBase; ++a.wn;
        a.s += d; a.sBase += s_PairBase; ++a.sn;
        ++s_Pairs; ++s_PairsW;
    }
    else
    {
        for(int k = 0; k < s_NSeg; ++k) { s_SegGpu[k] += s_FrGpu[k]; s_SegWall[k] += s_FrWall[k]; s_OccSum[k] += s_OccNow[k]; }
        s_DrainSum += s_DrainMs; ++s_SampleN;
        if(s_PairStage == 1) { s_PairBase = Shading(s_FrGpu); s_PairStage = 2; }
    }
    s_Sampling = false; s_SampleDone = true;
}

bool TakeSampleDone() { bool d = s_SampleDone; s_SampleDone = false; return d; }

void FrameStart(double nowSec)
{
    s_Depth = 1; s_Stack[0] = WORLD; s_Cur = WORLD; s_Sampling = false; s_FrameKind = 0;
    AblRelease();                                             // jaga-jaga (sebelum swap tidak terpanggil)
    if(s_Mode < 1) { s_PairStage = 0; return; }
    if(s_PairStage == 2)                                      // frame biasa pasangan selesai: frame tanpa fitur sekarang
    {
        s_PairStage = 0;
        const int v = s_NAbl ? AblPick() : -1;
        if(v >= 0) { s_AblCur = s_AblVar = v; BeginSample(2); return; }
    }
    s_PairStage = 0;
    if(s_SampleNext == 0.0) { s_SampleNext = nowSec + kSampleSec; return; }   // sampel pertama 5 dtk setelah mulai
    if(nowSec < s_SampleNext) return;
    const bool pairs = s_Mode >= 2;
    s_SampleNext = nowSec + (pairs ? kPairSec : kSampleSec);
    if(pairs) s_PairStage = 1;
    BeginSample(1);
}

void ClearWindow()
{
    memset(s_SegGpu, 0, sizeof(s_SegGpu)); memset(s_SegWall, 0, sizeof(s_SegWall)); memset(s_OccSum, 0, sizeof(s_OccSum));
    s_SampleN = 0; s_DrainSum = 0.0;
    for(int v = 0; v < s_NAbl; ++v) { s_Abl[v].w = s_Abl[v].wBase = 0.0; s_Abl[v].wn = 0; }
    s_PairsW = 0;
}

double WindowGpuMs()
{
    if(s_SampleN <= 0) return -1.0;
    double t = 0.0;
    for(int k = 0; k < s_NSeg; ++k) t += s_SegGpu[k];
    return t / s_SampleN;
}

void LogWindow()
{
    if(s_Mode < 1 || s_SampleN <= 0) { ClearWindow(); return; }
    const double n = s_SampleN, tot = WindowGpuMs();
    double wall = 0.0;
    int idx[MAX_SEG];
    for(int k = 0; k < s_NSeg; ++k) { idx[k] = k; wall += s_SegWall[k]; }
    wall /= n;
    for(int i = 1; i < s_NSeg; ++i) { int x = idx[i], j = i - 1; while(j >= 0 && s_SegGpu[idx[j]] < s_SegGpu[x]) { idx[j + 1] = idx[j]; --j; } idx[j + 1] = x; }
    char buf[1600];
    int o = snprintf(buf, sizeof(buf), "[GPU] per efek (%d frame sampel, glFinish): GPU %.2f ms/frame, frame sampel %.2f ms (+ %.1f ms menunggu frame sebelumnya)",
                     s_SampleN, tot, wall, s_DrainSum / n);
    for(int i = 0; i < s_NSeg && o < (int)sizeof(buf) - 140; ++i)
    {
        const int k = idx[i];
        const double g = s_SegGpu[k] / n;
        if(g < 0.005 && s_SegWall[k] / n < 0.005) continue;
        o += snprintf(buf + o, sizeof(buf) - (size_t)o, " | %s %.2f ms (%.0f%%)", s_Seg[k].name, g, tot > 0.0 ? g / tot * 100.0 : 0.0);
        if(s_Seg[k].flags & PASSES) o += snprintf(buf + o, sizeof(buf) - (size_t)o, ", %.1f pass/frame", s_OccSum[k] / n);
    }
    Log("%s", buf);
    if(s_Mode >= 2) LogAblation();
    ClearWindow();
}

void GetTestInfo(TestInfo* o)
{
    o->segs = s_NSeg; o->ablations = s_NAbl; o->samples = s_SampleN; o->pairs = s_Pairs;
    o->ablOn = s_AblOnN; o->ablOff = s_AblOffN; o->sampling = s_Sampling; o->cur = s_Cur; o->depth = s_Depth;
}

void SetClockForTest(double (*nowMs)(), void (*finish)()) { s_Now = nowMs; s_Finish = finish; }

int AblateForTest(const char* name, bool on)
{
    for(int v = 0; v < s_NAbl; ++v) if(!strcmp(s_Abl[v].name, name)) return s_Abl[v].fn(on) ? 1 : 0;
    return -1;
}

void ResetForTest()
{
    memset(s_Seg, 0, sizeof(s_Seg)); s_NSeg = 1; s_Refl = s_GamePost = -1; s_Mode = 0;
    memset(s_Abl, 0, sizeof(s_Abl)); s_NAbl = 0; s_Now = nullptr; s_Finish = nullptr;
    s_Depth = 0; s_Cur = 0; s_Sampling = s_SampleDone = false; s_SampleNext = s_Mark = s_DrainMs = 0.0;
    s_FrameKind = s_PairStage = 0; s_AblCur = s_AblVar = -1; s_AblNext = 0; s_Pairs = s_PairsW = 0; s_PairBase = 0.0;
    s_AblOnN = s_AblOffN = 0;
    ClearWindow();
}

} // namespace iris::gpuprof
