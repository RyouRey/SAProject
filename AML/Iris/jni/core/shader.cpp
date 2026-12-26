// shader.cpp - pengaturan [Shader], registri blok/makro, sumber tertanam (#include), penyusun program
#include "core/shader.h"
#include "core/shader_marks.h"
#include "platform/iris.h"
#include <string.h>

namespace iris::shader {

Settings g_Shader;
char g_ShaderDir[256] = "";

static const cfg::Key kKeys[] =
{
    cfg::Bool("DumpShaders", &g_Shader.dump, false, cfg::RESTART, "Simpan shader final",
              "simpan program shader final (vertex + fragment, juga teks asli game) ke files/Iris_shader/dump"),
    cfg::Int("DebugView", &g_Shader.debugView, 0, 0, 11, cfg::RESTART, "Tampilan debug",
             "tampilan debug: 0 normal, 1 arah normal, 2 oklusi prelight, 3 albedo, 4 cahaya lampu,\n"
             "5 iluminansi (biru 0.1 lux .. merah 100 klx), 6 transmisi udara, 7 bayangan collision,\n"
             "8 bayangan dinamis, 9 hujan, 10 GTAO, 11 diagnosa GTAO"),
    cfg::Bool("SpecularAA", &g_Shader.specularAA, true, cfg::RESTART, "Anti-aliasing spekular",
              "kekasaran dinaikkan sesuai variasi normal di layar: kilau tidak berkedip"),
    cfg::Bool("ProgramCache", &g_Shader.programCache, true, cfg::RESTART, "Cache program shader",
              "simpan biner program shader (files/Iris_shader/cache): pemuatan berikutnya tanpa compile ulang"),
};
const cfg::Section kSection = { "Shader", "Sistem shader: semua shader game diganti shader fisika Iris (SHADER.md).", kKeys,
                                IRIS_COUNTOF(kKeys) };

// ------------------------------------------------------------------ registri
static int s_Binding[BLOCK_COUNT] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
static bool (*s_Ready[BLOCK_COUNT])();
static const int kDefaultBinding[BLOCK_COUNT] = { 7, 8, 10, 11, 12, 13, 9, 14, 15, 16 };   // nilai makro saat blok mati

struct Def { char name[40]; char value[40]; };
static Def s_Defs[24];
static int s_DefCount = 0;

void SetBinding(int block, int binding, bool (*ready)())
{
    if(block < 0 || block >= BLOCK_COUNT) return;
    s_Binding[block] = binding;
    s_Ready[block] = ready;
}

int Binding(int block)
{
    if(block < 0 || block >= BLOCK_COUNT) return -1;
    if(block != BLOCK_WORLD && Binding(BLOCK_WORLD) < 0) return -1;
    if(s_Binding[block] < 0 || (s_Ready[block] && !s_Ready[block]())) return -1;
    return s_Binding[block];
}

bool Define(const char* name, const char* value)
{
    if(!name || !value || strlen(name) >= sizeof(Def::name) || strlen(value) >= sizeof(Def::value)) return false;
    Def* d = nullptr;
    for(int i = 0; i < s_DefCount; ++i)
        if(!strcmp(s_Defs[i].name, name)) d = &s_Defs[i];
    if(!d)
    {
        if(s_DefCount >= IRIS_COUNTOF(s_Defs)) return false;
        d = &s_Defs[s_DefCount++];
        strcpy(d->name, name);
    }
    strcpy(d->value, value);
    return true;
}

void ResetRegistryForTest()
{
    for(int& b : s_Binding) b = -1;
    for(auto& r : s_Ready) r = nullptr;
    s_DefCount = 0;
}

// ------------------------------------------------------------------ sumber
const EmbeddedShader* EmbeddedFind(const char* name)
{
    for(int i = 0, n = EmbeddedCount(); i < n; ++i)
        if(!strcmp(EmbeddedAt(i)->name, name)) return EmbeddedAt(i);
    return nullptr;
}

static const char* SkipWS(const char* p) { while(*p == ' ' || *p == '\t') ++p; return p; }

static bool Preprocess(const char* name, SB& out, int depth, SB& err)
{
    if(depth > 8) { err.fmt("#include terlalu dalam (>8) di %s\n", name); return false; }
    const EmbeddedShader* e = EmbeddedFind(name);
    if(!e) { err.fmt("shader %s tidak ada\n", name); return false; }
    const char* p = e->text;
    const char* end = e->text + e->size;
    for(int lineNo = 1; p < end; ++lineNo)
    {
        const char* nl = (const char*)memchr(p, '\n', (size_t)(end - p));
        const char* le = nl ? nl : end;
        const char* t = SkipWS(p);
        if(t < le && !strncmp(t, "#version", 8))
        {
            const char* v = SkipWS(t + 8);
            if(strncmp(v, "320", 3) || !memmem(v, (size_t)(le - v), "es", 2))
            {
                err.fmt("%s:%d: versi harus \"#version 320 es\" (tertulis: %.*s)\n", name, lineNo, (int)(le - t), t);
                return false;
            }
            out.add("\n");                                   // #version ditulis penyusun
        }
        else if(t < le && !strncmp(t, "#include", 8))
        {
            const char* q1 = (const char*)memchr(t + 8, '"', (size_t)(le - t - 8));
            const char* q2 = q1 ? (const char*)memchr(q1 + 1, '"', (size_t)(le - q1 - 1)) : nullptr;
            if(!q1 || !q2 || q2 - q1 - 1 >= 64)
            {
                err.fmt("%s:%d: format #include salah, pakai #include \"file\"\n", name, lineNo);
                return false;
            }
            char inc[64];
            memcpy(inc, q1 + 1, (size_t)(q2 - q1 - 1));
            inc[q2 - q1 - 1] = 0;
            if(!EmbeddedFind(inc)) { err.fmt("%s:%d: #include \"%s\" tidak ditemukan\n", name, lineNo, inc); return false; }
            out.add("#line 1\n");
            if(!Preprocess(inc, out, depth + 1, err)) return false;
            out.fmt("\n#line %d\n", lineNo + 1);
        }
        else out.add(p, (size_t)(le - p)).add("\n", 1);
        p = nl ? nl + 1 : end;
    }
    return true;
}

char* LoadSource(const char* name, SB& err)
{
    SB text;
    if(!Preprocess(name, text, 0, err)) return nullptr;
    return text.release();
}

// ------------------------------------------------------------------ penyusun
static const char kStageVS[] = "#define IRIS_STAGE_VERTEX 1\n#define IRIS_STAGE_FRAGMENT 0\n";
static const char kStageFS[] = "#define IRIS_STAGE_VERTEX 0\n#define IRIS_STAGE_FRAGMENT 1\n";

static char* Inject(const char* text, const char* defines, const char* stage)
{
    SB s;
    s.add("#version 320 es\n// ---- Iris: makro yang disuntikkan untuk program ini ----\n").add(stage);
    s.fmt("#define PHYS_DEBUG_VIEW %d\n#define PHYS_SPECULAR_AA %d\n", g_Shader.debugView, g_Shader.specularAA ? 1 : 0);
    for(int i = 0; i < s_DefCount; ++i) s.fmt("#define %s %s\n", s_Defs[i].name, s_Defs[i].value);
    s.add(defines);
    s.add("// ---- akhir makro ----\n#line 1\n").add(text);
    return s.release();
}

static void Block(SB& h, const char* name, const char* bindName, int block, bool use)
{
    int b = use ? Binding(block) : -1;
    h.fmt("#define IRIS_%s %d\n#define IRIS_%s_BINDING %d\n", name, b >= 0 ? 1 : 0, bindName, b >= 0 ? b : kDefaultBinding[block]);
}

// deferred: G-buffer (MODE) + RT float (FRAME). Benda padat digambar ke G-buffer di RT dunia, transparan & target
// lain forward (mode di blok CoreMode).
static bool DeferredOn()
{
    return Binding(BLOCK_MODE) >= 0 && Binding(BLOCK_FRAME) >= 0;
}

static void GameHeader(SB& h, uint32_t flags, int cat, int postId)
{
    h.fmt("#define IRIS_FLAGS 0x%08X\n#define IRIS_CATEGORY_%s 1\n", flags, g_CatNames[cat]);
    if(postId >= 0) h.fmt("#define IRIS_POST_%s 1\n", g_PostNames[postId]);
    // bit flag game -> IRIS_F_<nama> 0/1 (tanpa operasi bit di preprocessor shader)
    static const struct { const char* n; uint32_t b; } kBits[] =
    {
        { "ALPHATEST", SF_ALPHATEST }, { "LIGHTING", SF_LIGHTING }, { "ALPHAMOD", SF_ALPHAMOD },
        { "EMISSIVE", SF_EMISSIVE }, { "COLOR", SF_COLOR }, { "TEX0", SF_TEX0 }, { "ENVMAP", SF_ENVMAP },
        { "BONE3", SF_BONE3 }, { "BONE4", SF_BONE4 }, { "CAMNORMAL", SF_CAMNORMAL }, { "FOG", SF_FOG },
        { "TEXBIAS", SF_TEXBIAS }, { "BACKLIGHT", SF_BACKLIGHT }, { "DIRLIGHT1", SF_DIRLIGHT1 }, { "DIRLIGHT2", SF_DIRLIGHT2 },
        { "DIRLIGHT3", SF_DIRLIGHT3 }, { "DETAIL", SF_DETAIL }, { "TEXCOMP", SF_TEXCOMP },
        { "TEXPROJ", SF_TEXPROJ }, { "WATER", SF_WATER }, { "COLOR2", SF_COLOR2 }, { "GLOBALCOLOR", SF_GLOBALCOLOR },
        { "BYTENORMALS", SF_BYTENORMALS }, { "SPHEREXF", SF_SPHEREXF },
        { "SPHEREENV", SF_SPHEREENV }, { "TEXMATRIX", SF_TEXMATRIX }, { "GAMMA", SF_GAMMA },
    };
    const bool main = postId < 0;
    if(main)
        for(const auto& b : kBits) h.fmt("#define IRIS_F_%s %d\n", b.n, (flags & b.b) ? 1 : 0);
    Block(h, "COREWORLD", "COREWORLD", BLOCK_WORLD, true);
    Block(h, "SHADOWS", "SHADOW", BLOCK_SHADOW, true);
    Block(h, "CASTER", "CASTER", BLOCK_CASTER, true);
    Block(h, "FRAME", "FRAME", BLOCK_FRAME, true);
    Block(h, "LIGHTS", "LIGHTS", BLOCK_LIGHTS, main);
    Block(h, "DEFERRED", "MODE", BLOCK_MODE, main && DeferredOn());
    Block(h, "SSR", "SSR", BLOCK_SSR, main);
    Block(h, "ZONES", "ZONES", BLOCK_ZONES, main);
    Block(h, "SKY", "SKY", BLOCK_SKY, main);
    Block(h, "CLOUDS", "CLOUDS", BLOCK_CLOUDS, main);
}

static void Name(char* dst, size_t n, const char* s) { snprintf(dst, n, "%s", s); }

// vertex + fragment dengan makro yang sama. 1 siap, 0 file tidak ada, -1 error
static int Build(Program& out, const char* fsName, const char* vsName, const char* defines, SB& err)
{
    if(!EmbeddedFind(fsName) || !EmbeddedFind(vsName)) return 0;
    char* f = LoadSource(fsName, err);
    char* v = f ? LoadSource(vsName, err) : nullptr;
    if(!f || !v) { free(f); free(v); return -1; }
    out.fs = Inject(f, defines, kStageFS);
    out.vs = Inject(v, defines, kStageVS);
    Name(out.fsFile, sizeof(out.fsFile), fsName);
    Name(out.vsFile, sizeof(out.vsFile), vsName);
    free(f); free(v);
    return 1;
}

int ComposeMain(uint32_t flags, int cat, const char* markDefines, Program& out, SB& err)
{
    memset(&out, 0, sizeof(out));
    if(cat < 0 || cat >= CAT_POST) return 0;
    snprintf(out.name, sizeof(out.name), "%s_%08X", g_CatNames[cat], flags);
    char fn[48], vn[48];
    snprintf(fn, sizeof(fn), "%s.fragment", g_CatNames[cat]);
    snprintf(vn, sizeof(vn), "%s.vertex", g_CatNames[cat]);
    SB def;
    GameHeader(def, flags, cat, -1);
    if(markDefines) def.add(markDefines);
    return Build(out, fn, vn, def.c_str(), err);
}

int ComposeError(uint32_t flags, int cat, const char* markDefines, Program& out, SB& err)
{
    memset(&out, 0, sizeof(out));
    if(cat < 0 || cat >= CAT_POST) return 0;
    snprintf(out.name, sizeof(out.name), "error_%s_%08X", g_CatNames[cat], flags);
    char vn[48];
    snprintf(vn, sizeof(vn), "%s.vertex", g_CatNames[cat]);
    SB def;
    GameHeader(def, flags, cat, -1);
    if(markDefines) def.add(markDefines);
    return Build(out, "error.fragment", vn, def.c_str(), err);
}

int ComposePost(int postId, Program& out, SB& err)
{
    memset(&out, 0, sizeof(out));
    if(postId < 0 || postId >= POST_COUNT) return 0;
    snprintf(out.name, sizeof(out.name), "post_%s", g_PostNames[postId]);
    char fn[48];
    snprintf(fn, sizeof(fn), "post_%s.fragment", g_PostNames[postId]);
    SB def;
    GameHeader(def, 0, CAT_POST, postId);
    return Build(out, fn, "post.vertex", def.c_str(), err);
}

int ComposePass(const char* base, unsigned needs, Program& out, SB& err)
{
    memset(&out, 0, sizeof(out));
    snprintf(out.name, sizeof(out.name), "%s", base);
    char fn[48], vn[48];
    snprintf(fn, sizeof(fn), "%s.fragment", base);
    snprintf(vn, sizeof(vn), "%s.vertex", base);
    if(!EmbeddedFind(vn)) Name(vn, sizeof(vn), "fullscreen.vertex");   // pass layar penuh memakai vertex bersama
    SB def;
    Block(def, "COREWORLD", "COREWORLD", BLOCK_WORLD, true);
    Block(def, "SHADOWS", "SHADOW", BLOCK_SHADOW, needs & NEED_SHADOWS);
    Block(def, "CASTER", "CASTER", BLOCK_CASTER, false);
    Block(def, "FRAME", "FRAME", BLOCK_FRAME, true);
    Block(def, "LIGHTS", "LIGHTS", BLOCK_LIGHTS, needs & NEED_LIGHTS);
    // benda langit digambar di tengah dunia (RT utama + G-buffer): tulis nol ke target G-buffer
    Block(def, "DEFERRED", "MODE", BLOCK_MODE, (needs & NEED_GBUFFER) && DeferredOn());
    Block(def, "SKY", "SKY", BLOCK_SKY, needs & NEED_SKY);
    Block(def, "CLOUDS", "CLOUDS", BLOCK_CLOUDS, needs & NEED_CLOUDS);
    Block(def, "SSR", "SSR", BLOCK_SSR, needs & NEED_SSR);
    Block(def, "ZONES", "ZONES", BLOCK_ZONES, needs & NEED_ZONES);
    def.fmt("#define IRIS_PASS 1\n#define IRIS_PASS_%s 1\n", base);
    return Build(out, fn, vn, def.c_str(), err);
}

void ProgramFree(Program& p)
{
    free(p.vs); free(p.fs);
    p.vs = p.fs = nullptr;
}

} // namespace iris::shader
