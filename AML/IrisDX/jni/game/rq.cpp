// rq.cpp - lihat rq.h
#include "game/rq.h"
#include "game/events.h"
#include "game/sym.h"
#include "platform/hook.h"
#include "platform/iris.h"
#include "platform/log.h"
#include "platform/mem.h"
#include <stddef.h>
#include <string.h>

namespace iris::game::rq {

namespace {

typedef void (*Cmd)(char**);                 // RQCommandFunction = void(*)(char*&)

struct RQ                                    // RenderQueue (RenderQueue.h), 0x430 byte
{
    Cmd         commands[50];       // 0x000
    int         commandSizes[50];   // 0x190
    const char* commandNames[50];   // 0x258
    bool        multiThread;        // 0x3e8
    bool        useMutex;           // 0x3e9
    void*       commandMutex;       // 0x3f0
    char*       queueStart;         // 0x3f8
    char*       queueEnd;           // 0x400
    char*       renderPointer;      // 0x408
    bool        flushQueue;         // 0x410
    bool        finishQueue;        // 0x411
    char*       mainPointer;        // 0x418
    char*       mainWorkPointer;    // 0x420
    int         curQueueingCommand; // 0x428
};
static_assert(offsetof(RQ, commandSizes) == 0x190, "RenderQueue::commandSizes");
static_assert(offsetof(RQ, multiThread) == 0x3e8, "RenderQueue::multiThread");
static_assert(offsetof(RQ, commandMutex) == 0x3f0, "RenderQueue::commandMutex");
static_assert(offsetof(RQ, queueStart) == 0x3f8, "RenderQueue::queueStart");
static_assert(offsetof(RQ, mainPointer) == 0x418, "RenderQueue::mainPointer");
static_assert(offsetof(RQ, mainWorkPointer) == 0x420, "RenderQueue::mainWorkPointer");
static_assert(offsetof(RQ, curQueueingCommand) == 0x428, "RenderQueue::curQueueingCommand");
static_assert(sizeof(RQ) == 0x430, "sizeof(RenderQueue)");

const int kHeadroom = 0x400;                 // ambang Flush game (RenderQueue.h)

Handlers s_H;
RQ**     s_ppRQ = nullptr;                   // &renderQueue
RQ*      s_RQ = nullptr;                     // objek yang tabelnya sudah dipasang
Cmd      s_OrigSelect = nullptr, s_OrigSwap = nullptr, s_OrigMarker = nullptr, s_OrigDepth = nullptr, s_OrigBlend = nullptr, s_OrigFunc = nullptr;
StateSink s_State;
bool     s_Tracked = false;                  // perintah kedalaman & campuran terpasang
void   (*s_Process)(RQ*) = nullptr;
void   (*s_Flush)(RQ*) = nullptr;
void   (*s_MutexObtain)(void*) = nullptr;
void   (*s_MutexRelease)(void*) = nullptr;
void   (*O_Initialize)() = nullptr;      // statis (kode: new RenderQueue, x0 bukan this)
bool     s_CanEmit = false;
bool     s_WarnThread = false, s_WarnTable = false, s_WarnMap = false;

template<typename T> T Load(T* p) { return __atomic_load_n(p, __ATOMIC_ACQUIRE); }
template<typename T> void Store(T* p, T v) { __atomic_store_n(p, v, __ATOMIC_RELEASE); }

// ---- perintah (thread render)
void C_Select(char** pp)  { if(s_H.selectShader) s_H.selectShader(); Load(&s_OrigSelect)(pp); }
void C_Swap(char** pp)
{
    if(s_H.beforeSwap) s_H.beforeSwap();
    Load(&s_OrigSwap)(pp);
    if(s_H.afterSwap) s_H.afterSwap();
}
void C_Marker(char** pp)
{
    char* p = *pp;
    RQ* rq = Load(&s_RQ);
    if(rq && p && p >= rq->queueStart)
    {
        char* end = Load(&rq->mainPointer);
        uint32_t magic = 0;
        if(p + kPayload <= end) memcpy(&magic, p, 4);
        if(magic == kMagic)
        {
            uint32_t flags; uint64_t fn, user;
            memcpy(&flags, p + 4, 4);
            memcpy(&fn, p + 8, 8);
            memcpy(&user, p + 16, 8);
            *pp = p + kPayload;
            if(s_H.call) s_H.call(fn, user, flags);
            return;
        }
    }
    Load(&s_OrigMarker)(pp);                 // marker milik orang lain: perilaku asli
}

void C_DepthWrite(char** pp)
{
    uint32_t on = 0;
    memcpy(&on, *pp, 4);
    Load(&s_OrigDepth)(pp);
    if(s_State.depthWrite) s_State.depthWrite(on != 0);
}
void C_Blend(char** pp)
{
    uint32_t on = 0;
    memcpy(&on, *pp, 4);
    Load(&s_OrigBlend)(pp);
    if(s_State.blend) s_State.blend(on != 0);
}
void C_BlendFunc(char** pp)
{
    Load(&s_OrigFunc)(pp);
    if(s_State.blendFunc) s_State.blendFunc();
}

bool IsCode(Cmd f)
{
    bool x = false;
    return f && mem::IsMapped((uintptr_t)f, 4, nullptr, &x) && x;
}

// pasang satu perintah: fungsi asli dari tabel (kecuali sudah milik IrisDX)
void Put(RQ* rq, int id, Cmd mine, Cmd* orig)
{
    Cmd cur = rq->commands[id];
    if(cur != mine) Store(orig, cur);
    Store(&rq->commands[id], mine);
}

// nomor perintah menurut nama yang dicatat game di objeknya (hint = nomor yang diharapkan)
int FindCmd(RQ* rq, const char* name, int hint)
{
    for(int k = -1; k < CMD_COUNT; ++k)
    {
        const int i = k < 0 ? hint : k;
        const char* n = rq->commandNames[i];
        if(n && mem::IsMapped((uintptr_t)n, 24) && strcmp(n, name) == 0) return i;
    }
    return -1;
}

bool Patch(RQ* rq)
{
    if(!rq) return false;
    if(rq == Load(&s_RQ)) return true;
    if(!mem::IsMapped((uintptr_t)rq, sizeof(RQ)))
    {
        if(!s_WarnMap) { s_WarnMap = true; Log("[game] RenderQueue: objek %p tidak terpetakan", (void*)rq); }
        return false;
    }
    const int need[] = { CMD_SELECT_SHADER, CMD_SWAP, CMD_MARKER };
    for(int id : need)
        if(rq->commands[id] != C_Select && rq->commands[id] != C_Swap && rq->commands[id] != C_Marker && !IsCode(rq->commands[id]))
        {
            Log("[game] RenderQueue: perintah %d bukan kode -> tabel tidak dipasang", id);
            return false;
        }
    Put(rq, CMD_SELECT_SHADER, C_Select, &s_OrigSelect);
    Put(rq, CMD_SWAP, C_Swap, &s_OrigSwap);
    Put(rq, CMD_MARKER, C_Marker, &s_OrigMarker);
    struct { const char* name; int hint; Cmd mine; Cmd* orig; int id; } st[] =
    {
        { "rqEnableDepthWrite", 33, C_DepthWrite, &s_OrigDepth, -1 }, { "rqEnableBlend", 34, C_Blend, &s_OrigBlend, -1 },
        { "rqBlendFunc", 35, C_BlendFunc, &s_OrigFunc, -1 },
    };
    s_Tracked = true;
    for(auto& c : st)
    {
        c.id = FindCmd(rq, c.name, c.hint);
        if(c.id >= 0 && (rq->commands[c.id] == c.mine || IsCode(rq->commands[c.id]))) continue;
        s_Tracked = false; Log("[game] RenderQueue: perintah %s tidak ditemukan", c.name);
    }
    if(s_Tracked) for(auto& c : st) Put(rq, c.id, c.mine, c.orig);
    Store(&s_RQ, rq);
    Log("[game] RenderQueue dipasang: %s thread, antrean %ld KB, keadaan gambar %s (perintah %d, %d, %d)", rq->multiThread ? "multi" : "satu",
        (long)((rq->queueEnd - rq->queueStart) / 1024), s_Tracked ? "terbaca" : "TIDAK terbaca", st[0].id, st[1].id, st[2].id);
    return true;
}

void H_Initialize()
{
    O_Initialize();
    if(s_ppRQ && *s_ppRQ) Patch(*s_ppRQ);
}

} // namespace

bool Init(const Handlers& h)
{
    s_H = h;
    const Ref refs[] =
    {
        { "renderQueue",                   &s_ppRQ },
        { "_ZN11RenderQueue7ProcessEv",    &s_Process },
        { "_ZN11RenderQueue5FlushEv",      &s_Flush },
        { "_Z14OS_MutexObtainPv",          &s_MutexObtain },
        { "_Z15OS_MutexReleasePv",         &s_MutexRelease },
    };
    int miss = Resolve("rq", refs, IRIS_COUNTOF(refs));
    if(!s_ppRQ) { Log("[game] RenderQueue tidak ada -> pass IrisDX di thread render tidak bisa dipasang"); return false; }
    s_CanEmit = s_Process && s_Flush && s_MutexObtain && s_MutexRelease;
    uintptr_t init = game::Sym("_ZN11RenderQueue10InitializeEv");
    if(!init || !hook::Inline("rq", "RenderQueue::Initialize", init, (void*)H_Initialize, (void**)&O_Initialize))
        Log("[game] RenderQueue::Initialize tidak di-hook -> tabel dipasang dari CGame::Process");
    if(*s_ppRQ) Patch(*s_ppRQ);              // IrisDX dimuat setelah RenderQueue dibuat
    return miss == 0;
}

void EnsurePatched()
{
    RQ* rq = s_ppRQ ? *s_ppRQ : nullptr;
    if(rq && rq != Load(&s_RQ)) Patch(rq);
}

void OnState(const StateSink& s) { s_State = s; }
bool StateTracked() { return s_Tracked; }

bool Active() { return Load(&s_RQ) != nullptr && s_CanEmit; }

bool EmitCall(uint64_t fn, uint64_t user, uint32_t flags)
{
    if(!s_CanEmit || !s_ppRQ) return false;
    RQ* rq = *s_ppRQ;
    if(!rq) return false;
    if(!events::IsGameThread())
    {
        if(!s_WarnThread) { s_WarnThread = true; Log("[game] RenderQueue: rekam dari selain thread game diabaikan"); }
        return false;
    }
    if(rq != Load(&s_RQ) && !Patch(rq)) return false;
    if(rq->commands[CMD_MARKER] != C_Marker)
    {
        // diganti mod lain tanpa merantai: data panggilan tidak boleh dikirim (akan salah baca)
        if(!s_WarnTable) { s_WarnTable = true; Log("[game] RenderQueue: perintah 47 diganti mod lain -> pass IrisDX mati"); }
        return false;
    }
    char* w = rq->mainWorkPointer;
    if(!w) return false;
    uint32_t hdr = CMD_MARKER, magic = kMagic;
    rq->curQueueingCommand = CMD_MARKER;
    memcpy(w, &hdr, 4);
    memcpy(w + 4, &magic, 4);
    memcpy(w + 8, &flags, 4);
    memcpy(w + 12, &fn, 8);
    memcpy(w + 20, &user, 8);
    rq->mainWorkPointer = w + 4 + kPayload;
    if(rq->useMutex) s_MutexObtain(rq->commandMutex);
    uintptr_t delta = (uintptr_t)rq->mainWorkPointer - (uintptr_t)rq->mainPointer;
    __atomic_fetch_add((uintptr_t*)&rq->mainPointer, delta, __ATOMIC_ACQ_REL);
    if(rq->useMutex) s_MutexRelease(rq->commandMutex);
    if(!rq->multiThread) s_Process(rq);
    if(rq->mainPointer + kHeadroom > rq->queueEnd) s_Flush(rq);
    return true;
}

bool GetStats(Stats* s)
{
    RQ* rq = Load(&s_RQ);
    if(!rq) return false;
    s->multiThread = rq->multiThread;
    s->queueBytes = (long)(rq->queueEnd - rq->queueStart);
    s->usedBytes = (long)(Load(&rq->mainPointer) - Load(&rq->renderPointer));
    return true;
}

void* QueueForTest() { return s_RQ; }
void  ResetForTest()
{
    s_RQ = nullptr; s_ppRQ = nullptr; s_CanEmit = false;
    s_OrigSelect = s_OrigSwap = s_OrigMarker = nullptr;
    s_WarnThread = s_WarnTable = s_WarnMap = false;
}

} // namespace iris::game::rq
