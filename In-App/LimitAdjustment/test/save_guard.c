// Uji di PC: gcc -fsanitize=address,undefined -Wall test/save_guard.c -o /tmp/sg && /tmp/sg
#define _GNU_SOURCE
#include <assert.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#define LOGI(...) (printf(__VA_ARGS__), puts(""))
#define LOGW LOGI
// titik mati buatan: proses dihentikan paksa pada operasi ke-N
static int g_die = -1, g_op;
static void Op(void) { if (g_op++ == g_die) kill(getpid(), SIGKILL); }
static int t_rename(const char* a, const char* b) { Op(); int r = rename(a, b); Op(); return r; }
static int t_unlink(const char* a) { Op(); int r = unlink(a); Op(); return r; }
static int t_fclose(FILE* f) { Op(); return fclose(f); } // isi yang belum ditulis ikut hilang
#define fclose t_fclose
#define rename t_rename
#define unlink t_unlink
#include "../src/fix/save_guard.inc"
#undef fclose
#undef rename
#undef unlink

static char D[32], P[64], T[80], B[80], R[80];
static void Put(const char* p, unsigned seed, size_t size, int damage) { // damage: 0 utuh, 1 terpotong, 2 satu byte berubah, 3 kosong
    unsigned char* d = malloc(size);
    uint32_t sum = 0;
    memcpy(d, "BLOCK", 5);
    srand(seed);
    for (size_t i = 5; i < size; i++) d[i] = rand();
    memcpy(d + 5, &seed, 4);
    for (size_t i = 0; i < size - 4; i++) sum += d[i];
    memcpy(d + size - 4, &sum, 4);
    if (damage == 2) d[size / 2] ^= 1;
    FILE* f = fopen(p, "wb"); assert(f);
    fwrite(d, 1, damage == 3 ? 0 : damage == 1 ? size * 2 / 3 : size, f);
    fclose(f); free(d);
}
static unsigned Seed(const char* p) { unsigned s = 0; FILE* f = fopen(p, "rb"); if (!f) return 0; fseek(f, 5, 0); if (fread(&s, 4, 1, f) != 1) s = 0; fclose(f); return s; }
static bool Has(const char* p) { return access(p, F_OK) == 0; }
static void Clean(void) { unlink(P); unlink(T); unlink(B); unlink(R); }

int main(void) {
    strcpy(D, "/tmp/sgXXXXXX"); assert(mkdtemp(D));
    sprintf(P, "%s/GTASAsf1.b", D); sprintf(T, "%s.tmp", P); sprintf(B, "%s.bak", P); sprintf(R, "%s.rusak", P);
    static const size_t kSize[] = {1500, 32768, 32769, 32770, 32771, 32772, 65004, 65536, 65537, 195000, 400123};
    for (size_t i = 0; i < sizeof kSize / sizeof *kSize; i++) { // batas penyangga baca
        Put(P, 7, kSize[i], 0); assert(SvValid(P));
        for (int d = 1; d < 4; d++) { Put(P, 7, kSize[i], d); assert(!SvValid(P)); }
    }
    Clean();
    // simpan biasa
    Put(T, 1, 200000, 0); assert(SvCommit(T, P) && Seed(P) == 1 && !Has(B) && !Has(T));
    Put(T, 2, 210000, 0); assert(SvCommit(T, P) && Seed(P) == 2 && Seed(B) == 1);
    Put(T, 3, 210000, 0); assert(SvCommit(T, P) && Seed(P) == 3 && Seed(B) == 2);
    for (int d = 1; d < 4; d++) { Put(T, 4, 210000, d); assert(!SvCommit(T, P) && Seed(P) == 3 && Seed(B) == 2 && !Has(T)); } // tulisan rusak tidak dipakai
    Put(P, 9, 200000, 2); Put(T, 5, 200000, 0); assert(SvCommit(T, P) && Seed(P) == 5 && Seed(B) == 2); // save rusak tidak menggusur cadangan yang utuh
    Clean(); Put(T, 3, 200000, 2); assert(SvCommit(T, P)); Clean(); // belum ada yang bisa dilindungi: tidak menghalangi
    Put(P, 5, 200000, 0); Put(B, 2, 200000, 0);
    // pemulihan
    for (int d = 1; d < 4; d++) { Put(P, 6, 200000, d); SvRecover(D); assert(Seed(P) == 2 && SvValid(P) && SvValid(B) && Has(R)); unlink(R); }
    unlink(P); SvRecover(D); assert(!Has(P) && Has(B));                 // slot dihapus pemain: tidak dihidupkan lagi
    Put(P, 8, 200000, 0); SvRecover(D); assert(Seed(P) == 8 && Seed(B) == 2 && !Has(R)); // yang sehat tidak disentuh
    Put(B, 2, 200000, 1); Put(P, 8, 200000, 2); SvRecover(D); assert(Seed(P) == 8 && !Has(R)); // cadangan ikut rusak: jangan mengubah apa pun
    Clean();
    // game mati di setiap titik: sesudah mulai lagi selalu ada save utuh, isinya yang lama atau yang baru
    for (int phase = 0; phase < 4; phase++) for (int n = 0;; n++) {
        Clean(); Put(P, 11, 200000, 0); Put(B, 10, 200000, 0); Put(T, 12, 200000, phase & 1);
        if (phase >= 2) Put(P, 11, 200000, 1); // 2 dan 3: mati lagi saat memulihkan
        if (phase == 2) unlink(T);
        fflush(stdout);
        pid_t c = fork();
        if (!c) { g_op = 0; g_die = n; if (phase >= 2) SvRecover(D); else SvCommit(T, P); fflush(stdout); _exit(0); }
        int st; waitpid(c, &st, 0);
        SvRecover(D);
        const unsigned s = Seed(P);
        assert(SvValid(P) && !Has(T) && (s == 10 || s == 11 || s == 12) && (phase != 0 || s >= 11) && (phase != 1 || s == 11) && (phase < 2 || s == 10));
        if (WIFEXITED(st)) { assert(n >= 4); printf("tahap %d: %d titik mati, aman\n", phase, n); break; }
    }
    Clean(); rmdir(D); puts("LULUS");
}
