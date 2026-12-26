// mem.h - akses memori aman: cek pemetaan (/proc/self/maps), tulis kode/data, tambalan instruksi terverifikasi.
// Semua tulisan IrisDX ke memori game dicatat (pemilik, alamat, isi) supaya bisa diperiksa masih utuh atau ditimpa
// mod lain (JPatch) setelah semua mod dimuat.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace iris::mem {

// pointer bertanda (TBI Android 11+): byte teratas diabaikan
uintptr_t Untag(uintptr_t addr);

// [addr, addr+len) terpetakan & bisa dibaca; *writable = semua bisa ditulis, *exec = ada yang bisa dieksekusi
bool IsMapped(uintptr_t addr, size_t len, bool* writable = nullptr, bool* exec = nullptr);
void Invalidate();                        // peta berubah (dlopen, mprotect): baca ulang saat perlu

template<typename T> static inline bool Readable(const T* p, size_t n = 1)
{
    return p && IsMapped((uintptr_t)p, sizeof(T) * n);
}

// tulis (buka proteksi kalau perlu, bersihkan cache instruksi kalau kode). owner = nama untuk catatan & log.
bool Write(const char* owner, uintptr_t addr, const void* src, size_t len);

enum class PatchResult { Ok, NotMapped, Mismatch, WriteFailed };
const char* ResultName(PatchResult r);

// tambal n instruksi: isi sekarang harus sama dengan expect (bit yang 1 di mask; mask nullptr = semua bit).
// Kalau tidak sama, tidak ada yang ditulis (kode game berbeda dari yang diharapkan).
PatchResult PatchWords(const char* owner, uintptr_t addr, const uint32_t* expect, const uint32_t* mask,
                       const uint32_t* repl, int n);

// ---- catatan tulisan IrisDX
struct Record
{
    const char* owner;
    uintptr_t   addr;
    uint32_t    len;
    uint8_t     bytes[32];    // isi yang ditulis (maks 32 byte pertama dicatat)
};
int           RecordCount();
const Record* RecordAt(int i);
int           CountOverwritten(void (*each)(const Record& r, void* user) = nullptr, void* user = nullptr);
void          ResetRecords();     // uji

} // namespace iris::mem
