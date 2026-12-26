// shader_programs.cpp - program shader game: tabel per flag (+ 4 post effect), hook BuildSource/Build, log error,
// dump, ringkasan. Lihat shader.h.
#include "core/shader.h"
#include "core/frame.h"
#include "core/pass.h"
#include "core/shader_cache.h"
#include "core/shader_marks.h"
#include "game/shaderhooks.h"
#include "game/shaderflags.h"
#include "platform/fs.h"
#include "platform/gl.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <pthread.h>
#include <string.h>

#define SH_LOG(fmt, ...) Log("[shader] " fmt, ##__VA_ARGS__)

namespace iris::shader {

namespace sh = game::shaderhooks;
namespace vanilla = game::shaderflags;
static_assert((int)sh::POST_PIXEL_COUNT == (int)POST_COUNT, "urutan post game/shaderhooks = core/shader_marks");

namespace {

// state program: 0 baru, 1 IrisDX, 2 error.fragment, 3 shader asli game
enum { ST_NEW, ST_IRIS, ST_ERROR, ST_ORIGINAL };
// hasil Build: 1 IrisDX, 2 error.fragment, 3 asli (gagal), 4 asli (tanpa GLSL 3.20)
enum { OUT_IRIS = 1, OUT_ERROR, OUT_FAILED, OUT_ORIGINAL };

struct MainEntry
{
    uint32_t flags;
    int      cat;
    int      state;
    bool     logged, mismatch;
    char*    gameP;          // teks game (BuildSource asli): shader asli = cadangan terakhir, dump
    char*    gameV;
    char*    defines;        // makro baris asli (shader_marks, dari teks yang dibangun ulang dari data game)
    Probe*   probe;
    char     phP[24], phV[24];
    Program  prog;
};
struct PostEntry { char* gameP; char phP[24]; int state; bool logged; Program prog; };

constexpr int kMainCap = 512;
MainEntry*      s_Main;
int             s_NMain;
pthread_mutex_t s_Mtx = PTHREAD_MUTEX_INITIALIZER;
PostEntry       s_Post[POST_COUNT];
char*           s_PostGameV;
char            s_PostPhV[24] = "//IRIS:P:V\n";
bool            s_Installed;

struct Counters
{
    int buildSource, build, mixed, mismatch;
    int out[CAT_COUNT][5];
    uint32_t edits;          // PROBE_EDIT_* dari opsi JPatch
    int editedN;
    float fogMax;
};
Counters s_St;
int      s_ProgLines;
constexpr int kMaxProgLines = 400;
inline void Inc(int& v) { __atomic_add_fetch(&v, 1, __ATOMIC_RELAXED); }
inline int  Get(const int& v) { return __atomic_load_n(&v, __ATOMIC_RELAXED); }

vanilla::Caps s_Caps;
bool          s_CapsRead;

// ------------------------------------------------------------------ tabel
MainEntry* MainFind(uint32_t flags, bool create)
{
    for(int i = 0; i < s_NMain; ++i)
        if(s_Main[i].flags == flags) return &s_Main[i];
    if(!create) return nullptr;
    if(!s_Main) s_Main = (MainEntry*)calloc(kMainCap, sizeof(MainEntry));
    if(!s_Main || s_NMain >= kMainCap) return nullptr;
    MainEntry* e = &s_Main[s_NMain];
    e->flags = flags;
    __atomic_store_n(&s_NMain, s_NMain + 1, __ATOMIC_RELEASE);
    return e;
}

// ------------------------------------------------------------------ placeholder
struct PH { char kind; uint32_t id; bool valid; };

PH ParsePH(const char* s)
{
    PH ph = {};
    if(!s || strncmp(s, "//IRIS:", 7)) return ph;
    ph.kind = s[7];
    if(ph.kind == 'M')      { ph.id = (uint32_t)strtoul(s + 9, nullptr, 16); ph.valid = true; }
    else if(ph.kind == 'P')
    {
        if(s[9] == 'V') { ph.id = 0xFFFFFFFFu; ph.valid = true; }
        else            { ph.id = (uint32_t)atoi(s + 9); ph.valid = ph.id < POST_COUNT; }
    }
    return ph;
}

const char* OriginalOf(const PH& ph, bool fragment)
{
    if(ph.kind == 'M')
    {
        pthread_mutex_lock(&s_Mtx);
        MainEntry* e = MainFind(ph.id, false);
        pthread_mutex_unlock(&s_Mtx);
        return e ? (fragment ? e->gameP : e->gameV) : nullptr;
    }
    if(ph.kind == 'P') return fragment ? (ph.id < POST_COUNT ? s_Post[ph.id].gameP : nullptr) : s_PostGameV;
    return nullptr;
}

// ------------------------------------------------------------------ log & dump
void AppendNumbered(SB& s, const char* title, const char* src)
{
    s.fmt("\n==== %s ====\n", title);
    int ln = 1;
    for(const char* p = src; p && *p; )
    {
        const char* e = strchr(p, '\n');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        s.fmt("%5d| ", ln).add(p, n).add("\n", 1);
        if(!strncmp(p, "#line ", 6)) ln = atoi(p + 6); else ++ln;    // ikut #line = nomor baris file
        if(!e) break;
        p = e + 1;
    }
}

void WriteErrorLog(const char* name, const char* what, const char* msg, const Program* c)
{
    char dir[320]; snprintf(dir, sizeof(dir), "%s/log", g_ShaderDir);
    fs::MakeDirs(dir);
    char path[400]; snprintf(path, sizeof(path), "%s/%s.log", dir, name);
    SB s;
    s.fmt("IrisDX %s (shader) - %s gagal: %s\n", IRIS_VERSION, what, name);
    if(c) s.fmt("vertex: %s\nfragment: %s\n", c->vsFile, c->fsFile);
    s.add("\n").add(msg ? msg : "");
    if(c && c->vs) AppendNumbered(s, "VERTEX (setelah makro)", c->vs);
    if(c && c->fs) AppendNumbered(s, "FRAGMENT (setelah makro)", c->fs);
    fs::WriteText(path, s.c_str());
    // baris pertama pesan (lewati judul "[VERTEX]" dst.) ikut ke log utama
    const char* m = msg ? msg : "";
    while(*m == '[' || *m == '\n') { const char* e = strchr(m, '\n'); if(!e) break; m = e + 1; }
    SH_LOG("%s gagal (%s): %.*s -> files/IrisDX_shader/log/%s.log", what, name, (int)strcspn(m, "\n"), m, name);
}

void Dump(const Program& c, const char* gameP, const char* gameV, const char* rebuiltP, const char* rebuiltV, const char* info)
{
    if(!g_Shader.dump) return;
    char dir[320]; snprintf(dir, sizeof(dir), "%s/dump", g_ShaderDir);
    fs::MakeDirs(dir);
    char path[400];
    auto put = [&](const char* ext, const char* text)
    {
        if(!text) return;
        snprintf(path, sizeof(path), "%s/%s%s", dir, c.name, ext);
        fs::WriteText(path, text);
    };
    put(".vertex", c.vs);
    put(".fragment", c.fs);
    put(".original.vertex", gameV);
    put(".original.fragment", gameP);
    put(".rebuilt.vertex", rebuiltV);       // hanya kalau teks game beda dengan yang dibangun ulang dari data
    put(".rebuilt.fragment", rebuiltP);
    snprintf(path, sizeof(path), "%s/flags.txt", dir);
    if(FILE* f = fopen(path, "a")) { fprintf(f, "%s\n", info); fclose(f); }
}

// ------------------------------------------------------------------ GL
GLuint CompileOne(GLenum type, const char* src, SB& log)
{
    GLuint s = gl.glCreateShader(type);
    gl.glShaderSource(s, 1, &src, nullptr);
    gl.glCompileShader(s);
    GLint ok = 0;
    gl.glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if(ok) return s;
    char buf[4096] = {};
    gl.glGetShaderInfoLog(s, sizeof(buf) - 1, nullptr, buf);
    log.fmt("[%s]\n", type == GL_VERTEX_SHADER ? "VERTEX" : "FRAGMENT").add(buf).add("\n");
    gl.glDeleteShader(s);
    return 0;
}

// atribut ES2Shader::Build (urutan glBindAttribLocation di libGTASA 2.10)
const char* const kAttribNames[7] = { "Position", "TexCoord0", "Normal", "GlobalColor", "BoneWeight", "BoneIndices", "Color2" };

// uji compile + link terpisah: hanya kalau hook GOT cache tidak terpasang (error tidak tertangkap saat Build game)
bool TestProgram(const Program& c)
{
    SB log;
    GLuint vs = CompileOne(GL_VERTEX_SHADER, c.vs, log);
    GLuint fs = CompileOne(GL_FRAGMENT_SHADER, c.fs, log);
    bool ok = vs && fs;
    if(ok)
    {
        GLuint pr = gl.glCreateProgram();
        gl.glAttachShader(pr, vs);
        gl.glAttachShader(pr, fs);
        for(GLuint i = 0; i < 7; ++i) gl.glBindAttribLocation(pr, i, kAttribNames[i]);
        gl.glLinkProgram(pr);
        GLint st = 0;
        gl.glGetProgramiv(pr, GL_LINK_STATUS, &st);
        if(!st)
        {
            char buf[4096] = {};
            gl.glGetProgramInfoLog(pr, sizeof(buf) - 1, nullptr, buf);
            log.add("[LINK]\n").add(buf).add("\n");
            ok = false;
        }
        gl.glDeleteProgram(pr);
    }
    if(vs) gl.glDeleteShader(vs);
    if(fs) gl.glDeleteShader(fs);
    if(!ok) WriteErrorLog(c.name, "Compile/link", log.c_str(), &c);
    return ok;
}

int s_GLSL;     // 0 belum dicek, 1 = GLSL ES 3.20 ada, 2 = tidak
bool HasGLSL320()
{
    if(s_GLSL) return s_GLSL == 1;
    const char* sl = (const char*)gl.glGetString(GL_SHADING_LANGUAGE_VERSION);
    const char* gv = (const char*)gl.glGetString(GL_VERSION);
    const char* rd = (const char*)gl.glGetString(GL_RENDERER);
    int maj = 1, min = 0;
    if(sl)
    {
        const char* p = strstr(sl, "ES ");
        const char* q = p ? strstr(p + 3, "ES ") : nullptr;     // "OpenGL ES GLSL ES 3.20"
        if(q) p = q;
        if(p) sscanf(p + 3, "%d.%d", &maj, &min);
    }
    s_GLSL = (maj * 100 + min >= 320) ? 1 : 2;
    SH_LOG("GL: %s | %s | %s", gv ? gv : "?", rd ? rd : "?", sl ? sl : "?");
    if(s_GLSL != 1) SH_LOG("perangkat tidak mendukung GLSL ES 3.20 -> semua shader memakai shader asli game");
    return s_GLSL == 1;
}

// ------------------------------------------------------------------ build
sh::BuildFn     s_OrigBuild;
ProgCacheResult s_LastRes;          // thread render: hasil Build terakhir

bool CallBuild(void* self, const char* pxl, const char* vtx)
{
    return ProgCache_CallBuild(s_OrigBuild, self, pxl, vtx, &s_LastRes);
}

const char* CacheNote(char* buf, size_t n)
{
    const ProgCacheResult& r = s_LastRes;
    switch(r.kind)
    {
        case PCR_HIT:      snprintf(buf, n, " | cache %.0f ms", r.ms); break;
        case PCR_SAVED:    snprintf(buf, n, " | dikompilasi %.0f ms, disimpan ke cache", r.ms); break;
        case PCR_STALE:    snprintf(buf, n, " | biner cache ditolak driver, dikompilasi ulang %.0f ms", r.ms); break;
        case PCR_COMPILED: snprintf(buf, n, " | dikompilasi %.0f ms", r.ms); break;
        default:           snprintf(buf, n, " | %.0f ms", r.ms); break;
    }
    return buf;
}

// error.fragment (vertex kategori), lalu shader asli game
bool Fallback(void* self, uint32_t flags, int cat, const char* defines, const char* gameP, const char* gameV, int& outcome)
{
    if(cat >= 0 && cat < CAT_POST)
    {
        Program ep; SB err;
        if(ComposeError(flags, cat, defines, ep, err) == 1 && (ProgCache_GameHooked() || TestProgram(ep)))
        {
            bool r = CallBuild(self, ep.fs, ep.vs);
            bool linked = r && !s_LastRes.linkFailed;
            ProgramFree(ep);
            if(linked) { outcome = OUT_ERROR; return r; }
        }
        else ProgramFree(ep);
    }
    outcome = OUT_FAILED;
    return CallBuild(self, gameP, gameV);
}

bool BuildProgram(void* self, Program& pg, int& state, uint32_t flags, int cat, const char* defines,
                  const char* gameP, const char* gameV, int& outcome)
{
    if(state == ST_IRIS)
    {
        bool r = CallBuild(self, pg.fs, pg.vs);
        if(r && !s_LastRes.linkFailed) { outcome = OUT_IRIS; return r; }
        // log compile/link dari hook GOT; program gagal tidak disimpan ke cache
        if(s_LastRes.log[0]) WriteErrorLog(pg.name, "Compile/link", s_LastRes.log, &pg);
        else WriteErrorLog(pg.name, "ES2Shader::Build", "game menolak program", &pg);
        state = ST_ERROR;
    }
    if(state == ST_ORIGINAL) { outcome = OUT_ORIGINAL; return CallBuild(self, gameP, gameV); }
    return Fallback(self, flags, cat, defines, gameP, gameV, outcome);
}

// state awal -> susun (& uji kalau error tidak tertangkap saat Build game)
void Prepare(int r, Program& pg, int& state, SB& err, const char* gameP, const char* gameV, const char* rebuiltP,
             const char* rebuiltV, const char* info)
{
    if(r == 0)
    {
        SH_LOG("file shader %s tidak ada -> shader asli game", pg.name);
        state = ST_ORIGINAL;
        return;
    }
    if(r < 0) { WriteErrorLog(pg.name, "Menyusun shader", err.c_str(), nullptr); state = ST_ERROR; return; }
    state = (ProgCache_GameHooked() || TestProgram(pg)) ? ST_IRIS : ST_ERROR;
    Dump(pg, gameP, gameV, rebuiltP, rebuiltV, info);
}

const char* OutcomeName(int o)
{
    switch(o)
    {
        case OUT_IRIS:   return "IrisDX";
        case OUT_ERROR:  return "GAGAL -> error.fragment";
        case OUT_FAILED: return "GAGAL -> shader asli";
        default:         return "shader asli";
    }
}

void Count(int cat, int outcome, bool& logged, const char* line)
{
    if(logged) return;
    logged = true;
    Inc(s_St.out[cat][outcome]);
    char note[96];
    if(__atomic_add_fetch(&s_ProgLines, 1, __ATOMIC_RELAXED) <= kMaxProgLines)
        SH_LOG("%s %s%s", line, OutcomeName(outcome), CacheNote(note, sizeof(note)));
}

bool BuildMain(void* self, uint32_t flags)
{
    pthread_mutex_lock(&s_Mtx);
    MainEntry* e = MainFind(flags, false);
    pthread_mutex_unlock(&s_Mtx);
    if(!e || !e->gameP) { SH_LOG("flag %08X tidak dikenal", flags); return false; }
    if(e->state == ST_NEW)
    {
        if(!HasGLSL320()) e->state = ST_ORIGINAL;
        else
        {
            SB err;
            int r = ComposeMain(flags, e->cat, e->defines, e->prog, err);
            const Probe& p = *e->probe;
            char info[256];
            snprintf(info, sizeof(info), "0x%08X = %-10s | skin%d/%d tex%d fog%d light%d env%d spec%d water%d alphatest%d(%.1f)%s",
                     flags, g_CatNames[e->cat], p.skin, p.boneInfl, p.tex0, p.fog, p.lighting, p.envmap, p.spec, p.water,
                     p.alphaTest, p.alphaRef, e->mismatch ? " | teks game BEDA" : "");
            SB rp, rv;
            if(e->mismatch && g_Shader.dump) { vanilla::BuildPS(flags, s_Caps, rp); vanilla::BuildVS(flags, s_Caps, rv); }
            Prepare(r, e->prog, e->state, err, e->gameP, e->gameV, rp.len ? rp.p : nullptr, rv.len ? rv.p : nullptr, info);
        }
    }
    int outcome = 0;
    bool r = BuildProgram(self, e->prog, e->state, flags, e->cat, e->defines, e->gameP, e->gameV, outcome);
    char line[48]; snprintf(line, sizeof(line), "0x%08X %-10s", flags, g_CatNames[e->cat]);
    Count(e->cat, outcome, e->logged, line);
    return r;
}

bool BuildPost(void* self, int id)
{
    PostEntry& p = s_Post[id];
    if(p.state == ST_NEW)
    {
        if(!HasGLSL320()) p.state = ST_ORIGINAL;
        else
        {
            SB err;
            int r = ComposePost(id, p.prog, err);
            char info[64]; snprintf(info, sizeof(info), "post_%s", g_PostNames[id]);
            Prepare(r, p.prog, p.state, err, p.gameP, s_PostGameV, nullptr, nullptr, info);
        }
    }
    int outcome = 0;
    bool r = BuildProgram(self, p.prog, p.state, 0, CAT_POST, nullptr, p.gameP, s_PostGameV, outcome);
    char line[48]; snprintf(line, sizeof(line), "post_%-9s", g_PostNames[id]);
    Count(CAT_POST, outcome, p.logged, line);
    return r;
}

// ------------------------------------------------------------------ catatan teks
const char* EditNames(uint32_t e, char* out, size_t n, float fogMax)
{
    out[0] = 0;
    auto add = [&](const char* t) { size_t l = strlen(out); snprintf(out + l, n - l, "%s%s", l ? ", " : "", t); };
    if(e & PROBE_EDIT_NOBIAS) add("bias tekstur dihapus");
    if(e & PROBE_EDIT_FOG) { char t[48]; snprintf(t, sizeof(t), "batas kabut %.2f (asli 0.90)", fogMax); add(t); }
    if(e & PROBE_EDIT_PEDSPEC) add("specular ped dihapus");
    if(e & PROBE_EDIT_DIFFUSE) add("baris tekstur diffuse tidak dikenali");
    return out;
}

void NoteEdits(uint32_t flags, const Probe& pr)
{
    if(!pr.edits) return;
    uint32_t old = __atomic_fetch_or(&s_St.edits, pr.edits, __ATOMIC_RELAXED);
    Inc(s_St.editedN);
    if(pr.edits & PROBE_EDIT_FOG) s_St.fogMax = pr.fogMax;
    uint32_t fresh = pr.edits & ~old;
    if(!fresh) return;
    char t[160]; EditNames(fresh, t, sizeof(t), pr.fogMax);
    SH_LOG("opsi JPatch mengubah shader game (flag %08X): %s -> shader IrisDX mengikuti", flags, t);
}

// posisi pertama yang beda: nomor baris + potongan kedua teks dari sedikit sebelum posisi itu
void FirstDiff(const char* a, const char* b, SB& out)
{
    size_t i = 0;
    int ln = 1;
    while(a[i] && a[i] == b[i]) { if(a[i] == '\n') ++ln; ++i; }
    size_t from = i > 24 ? i - 24 : 0;
    auto cut = [&](const char* t) {
        size_t n = strcspn(t + from, "\n");
        return (int)(n > 72 ? 72 : n);
    };
    out.fmt("baris %d, kolom %d: game \"%.*s\" | data \"%.*s\"", ln, (int)i, cut(a), a + from, cut(b), b + from);
}

// ------------------------------------------------------------------ hook
void OnSource(uint32_t flags, const char** pxl, const char** vtx)
{
    Inc(s_St.buildSource);
    pthread_mutex_lock(&s_Mtx);
    if(!s_CapsRead)
    {
        s_CapsRead = true;
        if(!vanilla::ReadCaps(&s_Caps)) SH_LOG("PERINGATAN: kemampuan RQCaps game tidak terbaca -> nilai bawaan dipakai");
    }
    MainEntry* e = MainFind(flags, true);
    if(e && !e->gameP)
    {
        // makro dari teks yang dibangun ulang dari data game (flag + RQCaps + opsi JPatch), bukan dari teks game:
        // teks game hanya dibandingkan (beda = mod lain / data tidak terbaca benar -> log + dump)
        SB rpb, rvb;
        vanilla::BuildPS(flags, s_Caps, rpb);
        vanilla::BuildVS(flags, s_Caps, rvb);
        const char* rp = rpb.c_str();
        const char* rv = rvb.c_str();
        e->gameP = strdup(*pxl);
        e->gameV = strdup(*vtx);
        e->probe = new Probe();
        ProbeVanilla(rp, rv, *e->probe);
        e->defines = strdup(e->probe->defines.c_str());
        e->cat = Classify(flags, *e->probe);
        NoteEdits(flags, *e->probe);
        e->mismatch = strcmp(rp, e->gameP) || strcmp(rv, e->gameV);
        if(e->mismatch && __atomic_add_fetch(&s_St.mismatch, 1, __ATOMIC_RELAXED) <= 4)
        {
            SB d;
            if(strcmp(rp, e->gameP)) { d.add("fragment "); FirstDiff(e->gameP, rp, d); }
            if(strcmp(rv, e->gameV)) { d.add(d.len ? "; vertex " : "vertex "); FirstDiff(e->gameV, rv, d); }
            SH_LOG("PERINGATAN: teks shader game (flag %08X) beda dengan yang dibangun dari data game: %s -> kirim log ini",
                   flags, d.c_str());
        }
        snprintf(e->phP, sizeof(e->phP), "//IRIS:M:%08X:F\n", flags);
        snprintf(e->phV, sizeof(e->phV), "//IRIS:M:%08X:V\n", flags);
    }
    pthread_mutex_unlock(&s_Mtx);
    if(e) { *pxl = e->phP; *vtx = e->phV; }
}

bool OnBuild(void* self, const char* pxl, const char* vtx, sh::BuildFn orig)
{
    s_OrigBuild = orig;
    Inc(s_St.build);
    PH p = ParsePH(pxl), v = ParsePH(vtx);
    if(!p.valid && !v.valid) return CallBuild(self, pxl, vtx);          // shader mod lain
    if(p.valid && v.valid && p.kind == 'M' && v.kind == 'M' && p.id == v.id) return BuildMain(self, p.id);
    if(p.valid && v.valid && p.kind == 'P' && v.kind == 'P' && p.id < POST_COUNT) return BuildPost(self, (int)p.id);
    // dipasangkan dengan shader mod lain -> sisi IrisDX memakai teks asli game
    if(__atomic_add_fetch(&s_St.mixed, 1, __ATOMIC_RELAXED) <= 8)
        SH_LOG("pasangan shader campuran (mod lain): sisi IrisDX memakai shader asli game");
    return CallBuild(self, p.valid ? OriginalOf(p, true) : pxl, v.valid ? OriginalOf(v, false) : vtx);
}

// pointer teks post effect game -> placeholder (teks asli disimpan)
void InstallPost()
{
    const char** v = sh::PostVertex();
    if(!v || !*v) { SH_LOG("contrastVShader tidak ada -> post effect memakai shader asli game"); return; }
    int n = 0;
    for(int i = 0; i < POST_COUNT; ++i)
    {
        const char** px = sh::PostPixel(i);
        if(!px || !*px || !strncmp(*px, "//IRIS:", 7)) continue;
        s_Post[i].gameP = strdup(*px);
        snprintf(s_Post[i].phP, sizeof(s_Post[i].phP), "//IRIS:P:%d\n", i);
        *px = s_Post[i].phP;
        ++n;
    }
    if(n && strncmp(*v, "//IRIS:", 7))
    {
        s_PostGameV = strdup(*v);
        *v = s_PostPhV;
    }
    SH_LOG("post effect: %d/%d diganti shader IrisDX", n, POST_COUNT);
}

void LogSources()
{
    static const char* const need[] = { "dx.glsl", "dx_config.glsl", "world.vs.glsl", "world.fs.glsl", "world_kind.glsl", "sky.glsl", "shadow.glsl", "lights.glsl",
                                        "light.vertex", "light.fragment", "half.fragment", "cloud.fragment", "ripple.fragment", "bloom.fragment",
                                        "final.fragment", "fetchfill.vertex", "fetchfill.fragment", "fetchtest.fragment", "error.fragment", "post.vertex",
                                        "fullscreen.vertex" };
    static const char* const kExt[2] = { "fragment", "vertex" };
    SB miss;
    for(int c = 0; c < CAT_POST; ++c)
        for(const char* ext : kExt)
        {
            char n[48]; snprintf(n, sizeof(n), "%s.%s", g_CatNames[c], ext);
            if(!EmbeddedFind(n)) miss.fmt("%s%s", miss.len ? " " : "", n);
        }
    for(int i = 0; i < POST_COUNT; ++i)
    {
        char n[48]; snprintf(n, sizeof(n), "post_%s.fragment", g_PostNames[i]);
        if(!EmbeddedFind(n)) miss.fmt("%s%s", miss.len ? " " : "", n);
    }
    for(const char* n : need)
        if(!EmbeddedFind(n)) miss.fmt("%s%s", miss.len ? " " : "", n);
    if(miss.len) SH_LOG("PERINGATAN: shader tertanam tidak lengkap, TIDAK ADA: %s", miss.c_str());
    else SH_LOG("shader tertanam lengkap: %d file, hash %s", EmbeddedCount(), EmbeddedHash());
}

} // namespace

bool Init()
{
    snprintf(g_ShaderDir, sizeof(g_ShaderDir), "%s", (const char*)FilesPath("IrisDX_shader"));
    LogSources();
    SH_LOG("blok: dunia %d, bayangan %d, caster %d, kotak benda %d, lampu %d | DebugView %d", Binding(BLOCK_WORLD), Binding(BLOCK_SHADOW),
           Binding(BLOCK_CASTER), Binding(BLOCK_BOXES), Binding(BLOCK_LIGHTS), g_Shader.debugView);
    sh::Handlers h = { OnSource, OnBuild };
    s_Installed = sh::Install(h);
    if(!s_Installed) { SH_LOG("hook shader game TIDAK terpasang -> semua shader asli game"); return false; }
    InstallPost();
    ProgCache_Init();
    // program pass layar (cahaya, awan, pendar, ...) juga lewat cache
    static const pass::ProgramCache kCache = { ProgCache_LoadInternal, ProgCache_HintInternal, ProgCache_SaveInternal };
    pass::SetProgramCache(&kCache);
    frame::OnRender(frame::AFTER_SWAP, [](void*) {
        static unsigned n;
        if(++n % 300 == 0) ProgCache_LogDelta();     // program baru (loading area, kendaraan baru) -> log
    });
    return true;
}

void ResetForTest()
{
    for(int i = 0; i < s_NMain; ++i)
    {
        MainEntry& e = s_Main[i];
        free(e.gameP); free(e.gameV); free(e.defines); delete e.probe; ProgramFree(e.prog);
    }
    free(s_Main); s_Main = nullptr; s_NMain = 0;
    for(PostEntry& p : s_Post) { free(p.gameP); ProgramFree(p.prog); p = PostEntry(); }
    free(s_PostGameV); s_PostGameV = nullptr;
    memset(&s_St, 0, sizeof(s_St));
    s_ProgLines = 0; s_GLSL = 0; s_CapsRead = false; s_Caps = vanilla::Caps(); s_OrigBuild = nullptr; s_Installed = false;
    ProgCache_TestReset(true);
    sh::ResetForTest();
    pass::SetProgramCache(nullptr);
}

Stats GetStats()
{
    Stats s = {};
    s.buildSource = Get(s_St.buildSource);
    s.build = Get(s_St.build);
    s.mixed = Get(s_St.mixed);
    s.mismatch = Get(s_St.mismatch);
    for(int c = 0; c < CAT_COUNT; ++c)
    {
        s.file += Get(s_St.out[c][OUT_IRIS]);
        s.error += Get(s_St.out[c][OUT_ERROR]) + Get(s_St.out[c][OUT_FAILED]);
        s.original += Get(s_St.out[c][OUT_ORIGINAL]);
    }
    return s;
}

void LogSummary()
{
    if(!s_Installed) return;
    Stats st = GetStats();
    SB s;
    for(int c = 0; c < CAT_COUNT; ++c)
    {
        int n = 0;
        for(int o = 1; o < 5; ++o) n += Get(s_St.out[c][o]);
        if(n) s.fmt("%s%s %d", s.len ? ", " : "", g_CatNames[c], n);
    }
    SH_LOG("ringkasan: BuildSource %dx, ES2Shader::Build %dx | program IrisDX %d, gagal %d, asli %d | %s",
           st.buildSource, st.build, st.file, st.error, st.original, s.len ? s.c_str() : "belum ada program");
    if(!st.buildSource)
        SH_LOG("PERINGATAN: RQShader::BuildSource belum pernah terpanggil (mod lain memegang fungsi ini? lihat [hook])");
    if(st.mismatch) SH_LOG("PERINGATAN: %d kombinasi flag: teks shader game beda dengan data game", st.mismatch);
    uint32_t ed = __atomic_load_n(&s_St.edits, __ATOMIC_RELAXED);
    if(ed)
    {
        char t[160]; EditNames(ed, t, sizeof(t), s_St.fogMax);
        SH_LOG("opsi JPatch mengubah shader game di %d kombinasi flag: %s (diikuti)", Get(s_St.editedN), t);
    }
}

} // namespace iris::shader
