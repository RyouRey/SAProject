// hook.h - pemasangan hook IrisDX + catatannya.
//   Inline : awal fungsi game dibelokkan (lewat AML). Kalau fungsi sudah dibelokkan mod lain (JPatch), rantainya
//            tetap: IrisDX -> mod lain -> game.
//   GOT    : slot GOT impor (.rela.plt) diganti; isi lama (bisa hook mod lain) jadi *orig, jadi rantai juga utuh.
// Tiap hook dicatat: pemilik (modul IrisDX), nama, alamat, berhasil/tidak, dan apakah sudah dibelokkan library lain.
#pragma once
#include <stdint.h>

namespace iris::hook {

bool Inline(const char* owner, const char* name, uintptr_t target, void* fn, void** orig);
bool Got(const char* owner, const char* name, uintptr_t slot, void* fn, void** orig);

struct Entry
{
    const char* owner;
    const char* name;
    uintptr_t   target;          // awal fungsi (inline) atau slot GOT
    void*       fn;              // fungsi IrisDX
    bool        got;
    bool        ok;
    char        prior[48];       // library lain yang sudah membelokkan sebelum IrisDX ("" = tidak ada)
};
int          Count();
const Entry* At(int i);
int          CountFailed();
void         Reset();            // uji

// tujuan lompatan di awal fungsi (B, atau LDR Xn literal + BR Xn); 0 = bukan lompatan
uintptr_t JumpTarget(uintptr_t fn);

} // namespace iris::hook
