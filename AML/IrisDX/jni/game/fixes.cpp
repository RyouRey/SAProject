// fixes.cpp - lihat fixes.h
#include "game/fixes.h"
#include "game/sym.h"
#include "platform/hook.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <string.h>

namespace iris::game::fixes {

namespace {

void* (*s_GetFirstAtomic)(void*) = nullptr;
int   (*O_SortLODs)(const void*, const void*) = nullptr;
unsigned s_Null = 0;

uint64_t BufferId(const void* ent)
{
    if(!ent) return 0;
    uint8_t* obj = *(uint8_t* const*)((const uint8_t*)ent + 0x20);
    if(!obj) return 0;
    if(obj[0] != 1) { obj = s_GetFirstAtomic ? (uint8_t*)s_GetFirstAtomic(obj) : nullptr; if(!obj) return 0; }   // clump
    uint8_t* geo = *(uint8_t**)(obj + 0x30);
    if(!geo) return 0;
    uint8_t* res = *(uint8_t**)(geo + 0x98);
    if(!res) return 0;
    uint8_t* arr; memcpy(&arr, res + 0x5c, sizeof(arr));            // tidak sejajar 8 byte (ldur di kode asli)
    if(!arr)
    {
        if(s_Null++ == 0) Log("[game] sortLODs: LOD tanpa buffer GPU dilewati (crash emu_ArraysGetID game dicegah)");
        return 0;
    }
    uint64_t id; memcpy(&id, arr + 0x30, 8);
    return id;
}

int H_SortLODs(const void* a, const void* b)
{
    uint64_t ia = BufferId(*(void* const*)a), ib = BufferId(*(void* const*)b);
    return ia > ib ? -1 : (ia < ib ? 1 : 0);
}

} // namespace

bool Install()
{
    uintptr_t sort = 0;
    const Ref refs[] =
    {
        { "_Z8sortLODsPKvS0_",            &sort },
        { "_Z14GetFirstAtomicP7RpClump",  &s_GetFirstAtomic },
    };
    Resolve("fixes", refs, IRIS_COUNTOF(refs));
    bool ok = sort && s_GetFirstAtomic && hook::Inline("fixes", "sortLODs", sort, (void*)H_SortLODs, (void**)&O_SortLODs);
    if(!ok) Log("[game] sortLODs aman TIDAK terpasang -> crash emu_ArraysGetID (LOD baru) tetap mungkin");
    return ok;
}

unsigned LodWithoutBuffer() { return s_Null; }
uint64_t LodBufferIdForTest(const void* e) { return BufferId(e); }

} // namespace iris::game::fixes
