// Urutan asli game: isi APK -> files/ -> OBB. Dengan hook ini: files/ -> isi APK -> OBB.
#include "limitadjustment.h"
#include <stdio.h>
#include <stdlib.h>

struct NvFile { int kind; void* handle; }; // kind 1 = FILE*, 0 = AAsset*

extern "C" { __attribute__((visibility("hidden"))) uintptr_t la_nvfopen_next = 0; } // NvFOpen + 16
static const char* s_root; // StorageRootBuffer milik game

#ifdef __aarch64__
extern "C" NvFile* la_nvfopen_orig(const char* base, const char* name, bool external, bool read);
asm(R"(
    .text
    .p2align 2
    .hidden la_nvfopen_orig
    .globl la_nvfopen_orig
    .type la_nvfopen_orig, %function
la_nvfopen_orig:
    stp x28, x25, [sp, #-0x50]!
    stp x24, x23, [sp, #0x10]
    stp x22, x21, [sp, #0x20]
    stp x20, x19, [sp, #0x30]
    adrp x17, la_nvfopen_next
    ldr x17, [x17, :lo12:la_nvfopen_next]
    br x17
    .size la_nvfopen_orig, .-la_nvfopen_orig
)");
#else
static NvFile* la_nvfopen_orig(const char*, const char*, bool, bool) { return nullptr; }
#endif

static NvFile* NvFOpen_Hook(const char* base, const char* name, bool external, bool read) {
    if (base && name && name[0] && name[0] != '/' && read && !external && s_root && s_root[0]) {
        char path[640];
        int n = snprintf(path, sizeof path, "%s/%s%s", s_root, base, name);
        if (n > 0 && n < (int)sizeof path)
            if (FILE* f = fopen(path, "rb")) {
                if (NvFile* r = (NvFile*)malloc(sizeof(NvFile))) { r->kind = 1; r->handle = f; return r; }
                fclose(f);
            }
    }
    return la_nvfopen_orig(base, name, external, read);
}

bool FilesHook(uintptr_t base) {
    const uint32_t at = 0x31BBE4;
    uintptr_t to = (uintptr_t)&NvFOpen_Hook;
    s_root = (const char*)GameSym("StorageRootBuffer");
    if (!s_root) return false;
    la_nvfopen_next = base + at + 16;
    const Word w[] = {
        {at + 0,  0xA9BB67FC, 0x58000051},           // ldr x17, #8
        {at + 4,  0xA9015FF8, 0xD61F0220},           // br x17
        {at + 8,  0xA90257F6, (uint32_t)to},
        {at + 12, 0xA9034FF4, (uint32_t)((uint64_t)to >> 32)},
    };
    return PatchWords(base, "files_first", w, 4);
}
