// shader_cache.cpp - cache program shader di disk ([Shader] ProgramCache)
//
// Mali butuh 1-2 detik per program saat glLinkProgram (log SA Core Patch: ~190 program, loading > 2 menit, program yang
// baru dipakai di tengah permainan bikin tersendat). Program yang sudah berhasil di-link disimpan sebagai biner driver
// (glGetProgramBinary) di files/IrisDX_shader/cache; berikutnya dimuat lewat glProgramBinary (milidetik).
//
// Program game (ES2Shader::Build, shader IrisDX / asli / mod lain):
//   slot GOT libGTASA glCompileShader, glGetShaderiv, glLinkProgram diarahkan ke sini. Hanya selama Build yang
//   dibungkus ProgCache_CallBuild (thread render) perilakunya berubah:
//     cache ada   : glCompileShader ditunda (source tetap terpasang), COMPILE_STATUS dilaporkan 1, shader dilepas
//                   dari program lalu glLinkProgram diganti glProgramBinary (program tanpa shader terpasang).
//                   Biner ditolak (driver berubah) -> shader dipasang lagi & dikompilasi, link biasa, biner disimpan.
//     cache belum : link biasa (dengan GL_PROGRAM_BINARY_RETRIEVABLE_HINT) lalu biner disimpan.
//   Log error compile/link diambil di sini -> uji compile+link terpisah sebelum Build (dulu tiap program dikompilasi
//   dua kali) tidak perlu lagi, juga saat cache dimatikan.
//   Shader yang ditunda tetap tercatat di daftar shader game (dipakai ulang per kode): kalau dipakai program lain yang
//   di-link sungguhan, dikompilasi dulu tepat sebelum link.
// Program IrisDX sendiri (pass::CompileProgram: AO, SSR, HDR, bayangan, langit, ...): langsung lewat cache.
//
// Kunci = dua hash 64-bit berbeda dari jenis + source vertex + source fragment; isi file dicek magic, kunci, hash
// driver (GL_VENDOR/RENDERER/VERSION/GLSL), panjang dan checksum biner. Driver berubah -> cache dikosongkan.
// Batas: > 1500 file atau > 96 MB -> file paling lama tidak dipakai dihapus sampai <= 1000 file dan <= 64 MB.
#include "core/shader_cache.h"
#include "core/shader.h"
#include "game/sym.h"
#include "platform/fs.h"
#include "platform/gl.h"
#include "platform/hook.h"
#include "platform/log.h"
#include "platform/mem.h"
#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

namespace iris::shader {

#define PC_LOG(fmt, ...) Log("[shader] " fmt, ##__VA_ARGS__)

#define GL_COMPILE_STATUS_P                 0x8B81
#define GL_LINK_STATUS_P                    0x8B82
#define GL_INFO_LOG_LENGTH_P                0x8B84
#define GL_PROGRAM_BINARY_RETRIEVABLE_HINT_P 0x8257
#define GL_PROGRAM_BINARY_LENGTH_P          0x8741
#define GL_NUM_PROGRAM_BINARY_FORMATS_P     0x87FE
#define GL_VENDOR_P                         0x1F00
#define GL_RENDERER_P                       0x1F01
#define GL_VERSION_P                        0x1F02
#define GL_SHADING_LANGUAGE_VERSION_P       0x8B8C

#define PC_MAGIC     0x43504153u          // "SAPC"
#define PC_VERSION   1u
#define PC_MAX_BIN   (16u << 20)
#define PC_TRIM_FILES 1500
#define PC_TRIM_BYTES (96ll << 20)
#define PC_KEEP_FILES 1000
#define PC_KEEP_BYTES (64ll << 20)

struct PCHead
{
    uint32_t magic, version;
    uint64_t k1, k2, drv;
    uint32_t lenV, lenF;
    uint32_t format, length;
    uint64_t sum;
};

// ================================================================== hash (fungsi murni, diuji)
uint64_t ProgCache_Fnv(const void* data, size_t n, uint64_t h)
{
    const uint8_t* p = (const uint8_t*)data;
    for(size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 0x100000001B3ull; }
    return h;
}
static uint64_t Hash2(const void* data, size_t n, uint64_t h)
{
    const uint8_t* p = (const uint8_t*)data;
    for(size_t i = 0; i < n; ++i) { h = (h ^ p[i]) * 0xFF51AFD7ED558CCDull; h ^= h >> 29; }
    return h;
}
void ProgCache_Key(char kind, const char* vs, const char* fs, uint64_t* k1, uint64_t* k2)
{
    const uint8_t sep = 0xFF;
    size_t lv = vs ? strlen(vs) : 0, lf = fs ? strlen(fs) : 0;
    uint64_t a = ProgCache_Fnv(&kind, 1, 0xCBF29CE484222325ull);
    a = ProgCache_Fnv(vs, lv, a); a = ProgCache_Fnv(&sep, 1, a); a = ProgCache_Fnv(fs, lf, a);
    uint64_t b = Hash2(&kind, 1, 0x9E3779B97F4A7C15ull);
    b = Hash2(vs, lv, b); b = Hash2(&sep, 1, b); b = Hash2(fs, lf, b);
    *k1 = a; *k2 = b;
}

// ================================================================== GL opsional
static void (*P_ProgramBinary)(GLuint, GLenum, const void*, GLsizei);
static void (*P_GetProgramBinary)(GLuint, GLsizei, GLsizei*, GLenum*, void*);
static void (*P_ProgramParameteri)(GLuint, GLenum, GLint);
static void (*P_GetAttachedShaders)(GLuint, GLsizei, GLsizei*, GLuint*);
static void (*P_DetachShader)(GLuint, GLuint);

// fungsi asli di slot GOT libGTASA (bisa hook mod lain: dipanggil berantai)
static void (*O_Compile)(GLuint);
static void (*O_GetShaderiv)(GLuint, GLenum, GLint*);
static void (*O_Link)(GLuint);
static bool s_Hooked;

// ================================================================== status & statistik
static int      s_State;              // 0 belum dicek, 1 aktif, 2 tidak tersedia
static uint64_t s_Drv;
static char     s_Dir[320];
static int      s_Formats;
struct PCStats { int hit, saved, stale, compiled, fail, rejected; double msHit, msMiss; long long rd, wr; };
static PCStats  s_St, s_Logged;

static double NowMs() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static void DrainErrors() { if(gl.glGetError) for(int i = 0; i < 16 && gl.glGetError() != 0; ++i) {} }

static void LoadOptional()
{
    static bool done = false;
    if(done) return;
    done = true;
    void* g = dlopen("libGLESv3.so", RTLD_NOW);
    if(!g) g = dlopen("libGLESv2.so", RTLD_NOW);
    if(!g) g = dlopen("libGLESv2.so.2", RTLD_NOW);
    if(!g) return;
    *(void**)&P_ProgramBinary      = dlsym(g, "glProgramBinary");
    *(void**)&P_GetProgramBinary   = dlsym(g, "glGetProgramBinary");
    *(void**)&P_ProgramParameteri  = dlsym(g, "glProgramParameteri");
    *(void**)&P_GetAttachedShaders = dlsym(g, "glGetAttachedShaders");
    *(void**)&P_DetachShader       = dlsym(g, "glDetachShader");
}

static void PathOf(char* out, size_t n, uint64_t k1, const char* ext)
{
    snprintf(out, n, "%s/%016llx%s", s_Dir, (unsigned long long)k1, ext);
}

struct DirEnt { char name[40]; time_t mt; long long size; };
static int CmpAge(const void* a, const void* b)
{
    time_t x = ((const DirEnt*)a)->mt, y = ((const DirEnt*)b)->mt;
    return x < y ? -1 : x > y ? 1 : 0;
}

// isi folder cache: wipe = hapus semua .bin; kalau tidak, pangkas yang paling lama tidak dipakai bila melewati batas
static void ScanDir(bool wipe, int* files, long long* bytes)
{
    *files = 0; *bytes = 0;
    DIR* d = opendir(s_Dir);
    if(!d) return;
    int cap = 256, n = 0;
    DirEnt* v = (DirEnt*)malloc(sizeof(DirEnt) * cap);
    struct dirent* e;
    while((e = readdir(d)))
    {
        size_t l = strlen(e->d_name);
        bool bin = l > 4 && !strcmp(e->d_name + l - 4, ".bin"), tmp = l > 4 && !strcmp(e->d_name + l - 4, ".tmp");
        if(!bin && !tmp) continue;
        char p[600]; snprintf(p, sizeof(p), "%s/%s", s_Dir, e->d_name);
        struct stat st;
        if(wipe || tmp || l >= sizeof(v->name)) { unlink(p); continue; }    // .tmp = sisa tulis yang terputus
        if(stat(p, &st) != 0) continue;
        if(n == cap) { cap *= 2; DirEnt* nv = (DirEnt*)realloc(v, sizeof(DirEnt) * cap); if(!nv) break; v = nv; }
        memcpy(v[n].name, e->d_name, l + 1);
        v[n].mt = st.st_mtime; v[n].size = (long long)st.st_size;
        *bytes += v[n].size; ++n;
    }
    closedir(d);
    if(n > PC_TRIM_FILES || *bytes > PC_TRIM_BYTES)
    {
        qsort(v, n, sizeof(DirEnt), CmpAge);
        int del = 0;
        for(int i = 0; i < n && (n - del > PC_KEEP_FILES || *bytes > PC_KEEP_BYTES); ++i)
        {
            char p[600]; snprintf(p, sizeof(p), "%s/%s", s_Dir, v[i].name);
            if(unlink(p) == 0) { *bytes -= v[i].size; ++del; }
        }
        PC_LOG("cache program dipangkas: %d file paling lama tidak dipakai dihapus", del);
        n -= del;
    }
    *files = n;
    free(v);
}

// thread render, saat program pertama
static bool Ready()
{
    if(s_State) return s_State == 1;
    s_State = 2;
    LoadOptional();
    if(!g_Shader.programCache) { PC_LOG("cache program nonaktif ([Shader] ProgramCache=0)"); return false; }
    if(!gl.glGetString || !gl.glGetIntegerv || !P_ProgramBinary || !P_GetProgramBinary || !P_GetAttachedShaders || !P_DetachShader)
    { PC_LOG("cache program tidak tersedia: glProgramBinary/glGetProgramBinary/glDetachShader tidak ada"); return false; }
    GLint nf = 0;
    gl.glGetIntegerv(GL_NUM_PROGRAM_BINARY_FORMATS_P, &nf);
    DrainErrors();
    s_Formats = nf;
    if(nf <= 0) { PC_LOG("cache program tidak tersedia: driver tidak punya format biner program (GL_NUM_PROGRAM_BINARY_FORMATS 0)"); return false; }
    const char* sv[4] = { (const char*)gl.glGetString(GL_VENDOR_P), (const char*)gl.glGetString(GL_RENDERER_P),
                          (const char*)gl.glGetString(GL_VERSION_P), (const char*)gl.glGetString(GL_SHADING_LANGUAGE_VERSION_P) };
    char drv[600];
    snprintf(drv, sizeof(drv), "%s|%s|%s|%s", sv[0] ? sv[0] : "?", sv[1] ? sv[1] : "?", sv[2] ? sv[2] : "?", sv[3] ? sv[3] : "?");
    s_Drv = ProgCache_Fnv(drv, strlen(drv), 0xCBF29CE484222325ull ^ PC_VERSION);
    snprintf(s_Dir, sizeof(s_Dir), "%s/cache", g_ShaderDir);
    fs::MakeDirs(s_Dir);
    // info.txt: driver saat cache ditulis -> beda = semua biner lama tidak berguna
    char info[400]; snprintf(info, sizeof(info), "%s/info.txt", s_Dir);
    char want[700]; snprintf(want, sizeof(want), "IrisDX cache program v%u\n%s\n", PC_VERSION, drv);
    char have[700] = "";
    FILE* f = fopen(info, "rb");
    if(f) { size_t n = fread(have, 1, sizeof(have) - 1, f); have[n] = 0; fclose(f); }
    bool wipe = have[0] && strcmp(have, want) != 0;
    int files = 0; long long bytes = 0;
    ScanDir(wipe, &files, &bytes);
    if(strcmp(have, want) != 0 && !fs::WriteText(info, want))
    { PC_LOG("cache program tidak tersedia: folder %s tidak bisa ditulis", s_Dir); return false; }
    if(wipe) PC_LOG("driver GPU berubah -> cache program dikosongkan");
    s_State = 1;
    PC_LOG("cache program aktif: %d program tersimpan (%.1f MB) di %s | %d format biner driver", files, bytes / 1048576.0, s_Dir, nf);
    return true;
}

// ================================================================== baca / tulis entri
struct Blob { PCHead h; uint8_t* data; };

static bool ReadEntry(uint64_t k1, uint64_t k2, uint32_t lv, uint32_t lf, Blob& b)
{
    b.data = nullptr;
    char p[400]; PathOf(p, sizeof(p), k1, ".bin");
    int fd = open(p, O_RDONLY);
    if(fd < 0) return false;
    bool ok = read(fd, &b.h, sizeof(b.h)) == (ssize_t)sizeof(b.h)
           && b.h.magic == PC_MAGIC && b.h.version == PC_VERSION && b.h.k1 == k1 && b.h.k2 == k2 && b.h.drv == s_Drv
           && b.h.lenV == lv && b.h.lenF == lf && b.h.length > 0 && b.h.length <= PC_MAX_BIN;
    if(ok)
    {
        b.data = (uint8_t*)malloc(b.h.length);
        ok = b.data && read(fd, b.data, b.h.length) == (ssize_t)b.h.length
             && ProgCache_Fnv(b.data, b.h.length, 0xCBF29CE484222325ull) == b.h.sum;
    }
    close(fd);
    if(!ok)
    {
        free(b.data); b.data = nullptr;
        unlink(p);                                        // rusak / kunci lain: dibuang, nanti ditulis ulang
        ++s_St.rejected;
        return false;
    }
    s_St.rd += b.h.length;
    utimensat(AT_FDCWD, p, nullptr, 0);                   // waktu pakai terakhir (pemangkasan)
    return true;
}

static bool WriteEntry(GLuint prog, uint64_t k1, uint64_t k2, uint32_t lv, uint32_t lf)
{
    GLint len = 0;
    gl.glGetProgramiv(prog, GL_PROGRAM_BINARY_LENGTH_P, &len);
    if(len <= 0 || (uint32_t)len > PC_MAX_BIN) { DrainErrors(); return false; }
    uint8_t* data = (uint8_t*)malloc((size_t)len);
    if(!data) return false;
    GLsizei got = 0; GLenum fmt = 0;
    P_GetProgramBinary(prog, len, &got, &fmt, data);
    DrainErrors();
    bool ok = got > 0 && got <= len;
    if(ok)
    {
        PCHead h; memset(&h, 0, sizeof(h));
        h.magic = PC_MAGIC; h.version = PC_VERSION; h.k1 = k1; h.k2 = k2; h.drv = s_Drv;
        h.lenV = lv; h.lenF = lf; h.format = fmt; h.length = (uint32_t)got;
        h.sum = ProgCache_Fnv(data, (size_t)got, 0xCBF29CE484222325ull);
        char tmp[400], fin[400];
        PathOf(tmp, sizeof(tmp), k1, ".tmp"); PathOf(fin, sizeof(fin), k1, ".bin");
        int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        ok = fd >= 0;
        if(ok)
        {
            ok = write(fd, &h, sizeof(h)) == (ssize_t)sizeof(h) && write(fd, data, (size_t)got) == (ssize_t)got;
            close(fd);
            ok = ok && rename(tmp, fin) == 0;                // ditulis utuh dulu baru dipakai
            if(!ok) unlink(tmp);
        }
        if(ok) s_St.wr += got;
    }
    free(data);
    return ok;
}

static bool LoadBinary(GLuint prog, const Blob& b)
{
    DrainErrors();
    P_ProgramBinary(prog, b.h.format, b.data, (GLsizei)b.h.length);
    GLint ok = 0;
    gl.glGetProgramiv(prog, GL_LINK_STATUS_P, &ok);
    DrainErrors();
    return ok != 0;
}

static void Hint(GLuint prog)
{
    if(P_ProgramParameteri) { P_ProgramParameteri(prog, GL_PROGRAM_BINARY_RETRIEVABLE_HINT_P, 1); DrainErrors(); }
}

// ================================================================== shader yang kompilasinya ditunda
#define DEF_CAP 1024
static GLuint          s_Def[DEF_CAP];
static int             s_NDef;
static pthread_mutex_t s_DefMtx = PTHREAD_MUTEX_INITIALIZER;

static bool Def_Has(GLuint sh)
{
    if(!__atomic_load_n(&s_NDef, __ATOMIC_ACQUIRE)) return false;
    pthread_mutex_lock(&s_DefMtx);
    bool f = false;
    for(int i = 0; i < s_NDef && !f; ++i) f = s_Def[i] == sh;
    pthread_mutex_unlock(&s_DefMtx);
    return f;
}
static bool Def_Take(GLuint sh)               // hapus dari daftar; true kalau tadinya ada
{
    if(!__atomic_load_n(&s_NDef, __ATOMIC_ACQUIRE)) return false;
    pthread_mutex_lock(&s_DefMtx);
    bool f = false;
    for(int i = 0; i < s_NDef; ++i) if(s_Def[i] == sh) { s_Def[i] = s_Def[--s_NDef]; f = true; break; }
    pthread_mutex_unlock(&s_DefMtx);
    return f;
}
static bool Def_Add(GLuint sh)
{
    pthread_mutex_lock(&s_DefMtx);
    bool ok = s_NDef < DEF_CAP;
    if(ok) { bool dup = false; for(int i = 0; i < s_NDef; ++i) dup |= s_Def[i] == sh; if(!dup) s_Def[s_NDef++] = sh; }
    pthread_mutex_unlock(&s_DefMtx);
    return ok;
}
// shader yang ditunda tapi menempel di program yang akan di-link sungguhan -> kompilasi sekarang
static void Def_CompileAttached(GLuint prog)
{
    if(!__atomic_load_n(&s_NDef, __ATOMIC_ACQUIRE) || !P_GetAttachedShaders) return;
    GLuint sh[8]; GLsizei n = 0;
    P_GetAttachedShaders(prog, 8, &n, sh);
    for(int i = 0; i < n; ++i) if(Def_Take(sh[i])) O_Compile(sh[i]);
}

// ================================================================== konteks Build (thread render)
struct BuildCtx
{
    uint64_t k1, k2; uint32_t lv, lf;
    bool     cache;          // cache aktif untuk Build ini
    Blob     blob;           // entri yang ada (data != nullptr)
    int      kind;           // PCR_*
    bool     linkTried, linkFail, compileFail;
    char*    log; int logSize;
};
static __thread BuildCtx* t_Ctx;

static void AppendLog(BuildCtx* c, const char* head, const char* text)
{
    if(!c->log || c->logSize <= 0) return;
    size_t l = strlen(c->log);
    snprintf(c->log + l, (size_t)c->logSize - l, "[%s]\n%s\n", head, text ? text : "");
}

static void H_Compile(GLuint sh)
{
    BuildCtx* c = t_Ctx;
    if(c && c->blob.data && Def_Add(sh)) return;          // biner program ada: kompilasi ditunda
    Def_Take(sh);                                         // id dipakai ulang shader baru: tidak lagi ditunda
    O_Compile(sh);
}

static void H_GetShaderiv(GLuint sh, GLenum pname, GLint* out)
{
    if(pname == GL_COMPILE_STATUS_P && out && Def_Has(sh)) { *out = 1; return; }
    O_GetShaderiv(sh, pname, out);
    BuildCtx* c = t_Ctx;
    if(c && pname == GL_COMPILE_STATUS_P && out && !*out)
    {
        c->compileFail = true;
        GLint t = 0; O_GetShaderiv(sh, 0x8B4F /* GL_SHADER_TYPE */, &t);
        char buf[2048] = "";
        if(gl.glGetShaderInfoLog) gl.glGetShaderInfoLog(sh, sizeof(buf) - 1, nullptr, buf);
        AppendLog(c, t == 0x8B31 ? "VERTEX" : "FRAGMENT", buf);
    }
}

static void H_Link(GLuint prog)
{
    BuildCtx* c = t_Ctx;
    if(c && c->blob.data)
    {
        // biner dimuat ke program TANPA shader terpasang (pemakaian baku glProgramBinary). Memuatnya
        // dengan shader yang belum dikompilasi masih terpasang -> driver Mali crash (NULL) saat frame pertama yang
        // menggambar dengan program itu di-flush. Shader tetap milik game (daftar shader per kode, dihapus game).
        GLuint sh[8]; GLsizei n = 0;
        P_GetAttachedShaders(prog, 8, &n, sh);
        if(n < 0) n = 0;
        if(n > 8) n = 8;
        for(int i = 0; i < n; ++i) P_DetachShader(prog, sh[i]);
        if(LoadBinary(prog, c->blob)) { c->kind = PCR_HIT; c->linkTried = true; return; }
        for(int i = 0; i < n; ++i) gl.glAttachShader(prog, sh[i]);   // biner ditolak: pasang lagi, link biasa
        DrainErrors();
        c->kind = PCR_STALE;                              // simpan ulang setelah link
    }
    Def_CompileAttached(prog);
    if(c && c->cache) Hint(prog);
    O_Link(prog);
    if(!c) return;
    c->linkTried = true;
    GLint ok = 0;
    gl.glGetProgramiv(prog, GL_LINK_STATUS_P, &ok);
    if(!ok)
    {
        c->linkFail = true; c->kind = PCR_FAIL;
        char buf[2048] = "";
        gl.glGetProgramInfoLog(prog, sizeof(buf) - 1, nullptr, buf);
        AppendLog(c, "LINK", buf);
        return;
    }
    if(c->cache && WriteEntry(prog, c->k1, c->k2, c->lv, c->lf)) { if(c->kind != PCR_STALE) c->kind = PCR_SAVED; }
    else if(c->kind != PCR_STALE) c->kind = PCR_COMPILED;
}

// ================================================================== API
bool ProgCache_GameHooked() { return s_Hooked; }

bool ProgCache_CallBuild(bool (*build)(void*, const char*, const char*), void* self, const char* p, const char* v, ProgCacheResult* res)
{
    ProgCacheResult dummy;
    if(!res) res = &dummy;
    memset(res, 0, sizeof(*res));
    double t0 = NowMs();
    if(!s_Hooked || !p || !v || t_Ctx)
    {
        bool r = build(self, p, v);
        res->ms = (float)(NowMs() - t0);
        return r;
    }
    BuildCtx c; memset(&c, 0, sizeof(c));
    c.lv = (uint32_t)strlen(v); c.lf = (uint32_t)strlen(p);
    ProgCache_Key('G', v, p, &c.k1, &c.k2);
    c.cache = Ready();
    if(c.cache) ReadEntry(c.k1, c.k2, c.lv, c.lf, c.blob);
    c.log = res->log; c.logSize = (int)sizeof(res->log);
    t_Ctx = &c;
    bool r = build(self, p, v);
    t_Ctx = nullptr;
    free(c.blob.data);
    res->ms = (float)(NowMs() - t0);
    res->compileFailed = !r || c.compileFail;
    res->linkFailed = c.linkFail;
    res->kind = (res->compileFailed || res->linkFailed) ? PCR_FAIL : c.linkTried ? c.kind : PCR_NONE;
    switch(res->kind)
    {
        case PCR_HIT:      ++s_St.hit;      s_St.msHit += res->ms; break;
        case PCR_SAVED:    ++s_St.saved;    s_St.msMiss += res->ms; break;
        case PCR_STALE:    ++s_St.stale;    s_St.msMiss += res->ms; break;
        case PCR_COMPILED: ++s_St.compiled; s_St.msMiss += res->ms; break;
        case PCR_FAIL:     ++s_St.fail; break;
        default: break;
    }
    return r;
}

// program IrisDX (pass::CompileProgram)
unsigned ProgCache_LoadInternal(const char* vs, const char* fs)
{
    if(!vs || !fs || !Ready()) return 0;
    double t0 = NowMs();
    uint64_t k1, k2; ProgCache_Key('R', vs, fs, &k1, &k2);
    Blob b;
    if(!ReadEntry(k1, k2, (uint32_t)strlen(vs), (uint32_t)strlen(fs), b)) return 0;
    GLuint p = gl.glCreateProgram();
    bool ok = p && LoadBinary(p, b);
    free(b.data);
    if(!ok) { if(p) gl.glDeleteProgram(p); ++s_St.stale; return 0; }
    ++s_St.hit; s_St.msHit += NowMs() - t0;
    return p;
}
void ProgCache_HintInternal(unsigned prog) { if(Ready()) Hint(prog); }
void ProgCache_SaveInternal(unsigned prog, const char* vs, const char* fs, float ms)
{
    if(!prog || !vs || !fs || !Ready()) return;
    uint64_t k1, k2; ProgCache_Key('R', vs, fs, &k1, &k2);
    if(WriteEntry(prog, k1, k2, (uint32_t)strlen(vs), (uint32_t)strlen(fs))) ++s_St.saved; else ++s_St.compiled;
    s_St.msMiss += ms;
}

// ringkasan sejak catatan sebelumnya (thread render, bersama log [performa])
void ProgCache_LogDelta()
{
    PCStats d = s_St, o = s_Logged;
    int nHit = d.hit - o.hit, nMiss = (d.saved - o.saved) + (d.stale - o.stale) + (d.compiled - o.compiled), nFail = d.fail - o.fail;
    if(!nHit && !nMiss && !nFail) return;
    s_Logged = d;
    char fail[32] = ""; if(nFail) snprintf(fail, sizeof(fail), ", %d GAGAL", nFail);
    Log("[shader] program baru: %d dari cache (%.2f dtk), %d dikompilasi (%.1f dtk; %d disimpan, %d biner ditolak driver)%s | sesi: %d dari cache, %d dikompilasi, %.1f MB dibaca, %.1f MB ditulis",
             nHit, (d.msHit - o.msHit) / 1000.0, nMiss, (d.msMiss - o.msMiss) / 1000.0, (d.saved - o.saved) + (d.stale - o.stale), d.stale - o.stale,
             fail, d.hit, d.saved + d.stale + d.compiled, d.rd / 1048576.0, d.wr / 1048576.0);
}

// ================================================================== hook GOT (thread utama, init)
static bool HookSlot(uintptr_t slot, void* fn, void** orig, const char* name)
{
    if(!hook::Got("shader", name, slot, fn, orig)) { PC_LOG("slot GOT %s tidak bisa ditulis", name); return false; }
    return true;
}

bool ProgCache_InstallSlots(uintptr_t sCompile, uintptr_t sGetShaderiv, uintptr_t sLink)
{
    if(s_Hooked) return true;
    // semua slot dicek dulu: kalau satu tidak ada / kosong, tidak ada yang diubah
    const uintptr_t sl[3] = { sCompile, sGetShaderiv, sLink };
    const char* nm[3] = { "glCompileShader", "glGetShaderiv", "glLinkProgram" };
    for(int i = 0; i < 3; ++i)
    {
        if(!sl[i]) { PC_LOG("slot GOT %s di libGTASA tidak ditemukan", nm[i]); return false; }
        if(!mem::IsMapped(sl[i], 8) || !*(void**)sl[i]) { PC_LOG("slot GOT %s kosong / tidak terbaca", nm[i]); return false; }
    }
    O_Compile = *(void(**)(GLuint))sCompile; O_GetShaderiv = *(void(**)(GLuint, GLenum, GLint*))sGetShaderiv; O_Link = *(void(**)(GLuint))sLink;
    void* oc = nullptr; void* og = nullptr; void* ol = nullptr;
    bool ok = HookSlot(sGetShaderiv, (void*)H_GetShaderiv, &og, nm[1])
           && HookSlot(sCompile, (void*)H_Compile, &oc, nm[0])
           && HookSlot(sLink, (void*)H_Link, &ol, nm[2]);
    if(!ok)
    {
        // sebagian terpasang: kembalikan supaya game tetap memakai GL asli
        void* a = (void*)O_Compile; void* b = (void*)O_GetShaderiv; void* l = (void*)O_Link;
        if(*(void**)sCompile == (void*)H_Compile) mem::Write("shader: cache", sCompile, &a, sizeof(a));
        if(*(void**)sGetShaderiv == (void*)H_GetShaderiv) mem::Write("shader: cache", sGetShaderiv, &b, sizeof(b));
        if(*(void**)sLink == (void*)H_Link) mem::Write("shader: cache", sLink, &l, sizeof(l));
        return false;
    }
    s_Hooked = true;
    return true;
}

bool ProgCache_Init()
{
    LoadOptional();
    bool ok = ProgCache_InstallSlots(game::ImportSlot("glCompileShader"), game::ImportSlot("glGetShaderiv"), game::ImportSlot("glLinkProgram"));
    if(ok) PC_LOG("hook GOT glCompileShader/glGetShaderiv/glLinkProgram terpasang -> program game dikompilasi sekali (tanpa uji compile terpisah)%s",
                  g_Shader.programCache ? ", biner disimpan ke cache" : "");
    else PC_LOG("hook GOT GL tidak terpasang -> program game diuji compile terpisah seperti sebelumnya, tanpa cache (program IrisDX tetap lewat cache)");
    return ok;
}

void ProgCache_TestReset(bool unhook)
{
    s_State = 0; s_Drv = 0; s_Formats = 0; memset(&s_St, 0, sizeof(s_St)); memset(&s_Logged, 0, sizeof(s_Logged));
    pthread_mutex_lock(&s_DefMtx); s_NDef = 0; pthread_mutex_unlock(&s_DefMtx);
    if(unhook) s_Hooked = false;
}
int ProgCache_TestDeferred() { return s_NDef; }
void ProgCache_TestStats(int* hit, int* saved, int* stale, int* compiled, int* fail)
{ *hit = s_St.hit; *saved = s_St.saved; *stale = s_St.stale; *compiled = s_St.compiled; *fail = s_St.fail; }

} // namespace iris::shader
