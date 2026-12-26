// CheatMenu - menu overlay: digambar sendiri dengan OpenGL ES, input dari sentuhan layar.
// Tanpa libc++ (dibangun dengan -nostdlib++): hanya array statis dan fungsi C.
#include "ui.h"
#include "gamedata.h"
#include "armdata.h"
#include "extradata.h"
#include "font.h"
#include <dlfcn.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

void CmLog(const char* fmt, ...);

#ifndef CM_TARGET_FBO
#define CM_TARGET_FBO 0   // layar (framebuffer bawaan)
#endif

UIConfig g_ui;

// ============================ GL minimal ============================
typedef unsigned int GLenum, GLuint, GLbitfield;
typedef int GLint, GLsizei;
typedef float GLfloat;
typedef unsigned char GLboolean;
typedef long GLsizeiptr;

#define GL_TRIANGLES           0x0004
#define GL_TRIANGLE_STRIP      0x0005
#define GL_CULL_FACE           0x0B44
#define GL_DEPTH_TEST          0x0B71
#define GL_STENCIL_TEST        0x0B90
#define GL_VIEWPORT            0x0BA2
#define GL_BLEND               0x0BE2
#define GL_SCISSOR_BOX         0x0C10
#define GL_SCISSOR_TEST        0x0C11
#define GL_COLOR_WRITEMASK     0x0C23
#define GL_UNPACK_ALIGNMENT    0x0CF5
#define GL_TEXTURE_2D          0x0DE1
#define GL_UNSIGNED_BYTE       0x1401
#define GL_FLOAT               0x1406
#define GL_ALPHA               0x1906
#define GL_LINEAR              0x2601
#define GL_TEXTURE_MAG_FILTER  0x2800
#define GL_TEXTURE_MIN_FILTER  0x2801
#define GL_TEXTURE_WRAP_S      0x2802
#define GL_TEXTURE_WRAP_T      0x2803
#define GL_CLAMP_TO_EDGE       0x812F
#define GL_TEXTURE0            0x84C0
#define GL_ACTIVE_TEXTURE      0x84E0
#define GL_TEXTURE_BINDING_2D  0x8069
#define GL_ZERO                0
#define GL_ONE                 1
#define GL_SRC_ALPHA           0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_FUNC_ADD            0x8006
#define GL_BLEND_EQUATION_RGB  0x8009
#define GL_BLEND_EQUATION_ALPHA 0x883D
#define GL_BLEND_DST_RGB       0x80C8
#define GL_BLEND_SRC_RGB       0x80C9
#define GL_BLEND_DST_ALPHA     0x80CA
#define GL_BLEND_SRC_ALPHA     0x80CB
#define GL_ARRAY_BUFFER        0x8892
#define GL_ARRAY_BUFFER_BINDING 0x8894
#define GL_STREAM_DRAW         0x88E0
#define GL_FRAGMENT_SHADER     0x8B30
#define GL_VERTEX_SHADER       0x8B31
#define GL_COMPILE_STATUS      0x8B81
#define GL_LINK_STATUS         0x8B82
#define GL_CURRENT_PROGRAM     0x8B8D
#define GL_FRAMEBUFFER         0x8D40
#define GL_FRAMEBUFFER_BINDING 0x8CA6
#define GL_VERTEX_ARRAY_BINDING 0x85B5

#define GLFN(ret, name, args) static ret (*q_##name) args = nullptr;
GLFN(void, glGetIntegerv, (GLenum, GLint*))
GLFN(void, glGetBooleanv, (GLenum, GLboolean*))
GLFN(GLboolean, glIsEnabled, (GLenum))
GLFN(void, glEnable, (GLenum))
GLFN(void, glDisable, (GLenum))
GLFN(void, glColorMask, (GLboolean, GLboolean, GLboolean, GLboolean))
GLFN(GLuint, glCreateShader, (GLenum))
GLFN(void, glShaderSource, (GLuint, GLsizei, const char* const*, const GLint*))
GLFN(void, glCompileShader, (GLuint))
GLFN(void, glGetShaderiv, (GLuint, GLenum, GLint*))
GLFN(void, glGetShaderInfoLog, (GLuint, GLsizei, GLsizei*, char*))
GLFN(GLuint, glCreateProgram, (void))
GLFN(void, glAttachShader, (GLuint, GLuint))
GLFN(void, glBindAttribLocation, (GLuint, GLuint, const char*))
GLFN(void, glLinkProgram, (GLuint))
GLFN(void, glGetProgramiv, (GLuint, GLenum, GLint*))
GLFN(void, glUseProgram, (GLuint))
GLFN(GLint, glGetUniformLocation, (GLuint, const char*))
GLFN(void, glUniform1i, (GLint, GLint))
GLFN(void, glUniform1f, (GLint, GLfloat))
GLFN(void, glUniform2f, (GLint, GLfloat, GLfloat))
GLFN(void, glUniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat))
GLFN(void, glGenTextures, (GLsizei, GLuint*))
GLFN(void, glBindTexture, (GLenum, GLuint))
GLFN(void, glTexParameteri, (GLenum, GLenum, GLint))
GLFN(void, glTexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*))
GLFN(void, glPixelStorei, (GLenum, GLint))
GLFN(void, glActiveTexture, (GLenum))
GLFN(void, glGenBuffers, (GLsizei, GLuint*))
GLFN(void, glBindBuffer, (GLenum, GLuint))
GLFN(void, glBufferData, (GLenum, GLsizeiptr, const void*, GLenum))
GLFN(void, glVertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void*))
GLFN(void, glEnableVertexAttribArray, (GLuint))
GLFN(void, glDisableVertexAttribArray, (GLuint))
GLFN(void, glDrawArrays, (GLenum, GLint, GLsizei))
GLFN(void, glViewport, (GLint, GLint, GLsizei, GLsizei))
GLFN(void, glScissor, (GLint, GLint, GLsizei, GLsizei))
GLFN(void, glBindFramebuffer, (GLenum, GLuint))
GLFN(void, glBlendFuncSeparate, (GLenum, GLenum, GLenum, GLenum))
GLFN(void, glBlendEquationSeparate, (GLenum, GLenum))
GLFN(void, glGenVertexArrays, (GLsizei, GLuint*))
GLFN(void, glBindVertexArray, (GLuint))
#undef GLFN

static bool g_glLoaded = false, g_glReady = false, g_glFailed = false;
static GLuint g_prog, g_tex, g_vbo, g_vao;
static GLint  u_screen, u_color, u_rect, u_rad, u_mode, u_tex;

static bool LoadGLFuncs()
{
    void* gl = dlopen("libGLESv2.so", RTLD_NOW);
    if (!gl) { CmLog("Gagal membuka libGLESv2.so"); return false; }
    bool ok = true;
#define L(name) q_##name = (decltype(q_##name))dlsym(gl, #name); if (!q_##name) { CmLog("Fungsi GL hilang: %s", #name); ok = false; }
    L(glGetIntegerv) L(glGetBooleanv) L(glIsEnabled) L(glEnable) L(glDisable) L(glColorMask)
    L(glCreateShader) L(glShaderSource) L(glCompileShader) L(glGetShaderiv) L(glGetShaderInfoLog)
    L(glCreateProgram) L(glAttachShader) L(glBindAttribLocation) L(glLinkProgram) L(glGetProgramiv)
    L(glUseProgram) L(glGetUniformLocation) L(glUniform1i) L(glUniform1f) L(glUniform2f) L(glUniform4f)
    L(glGenTextures) L(glBindTexture) L(glTexParameteri) L(glTexImage2D) L(glPixelStorei) L(glActiveTexture)
    L(glGenBuffers) L(glBindBuffer) L(glBufferData) L(glVertexAttribPointer) L(glEnableVertexAttribArray)
    L(glDisableVertexAttribArray) L(glDrawArrays) L(glViewport) L(glScissor) L(glBindFramebuffer)
    L(glBlendFuncSeparate) L(glBlendEquationSeparate)
#undef L
    // ES3 (opsional): VAO sendiri agar state atribut game tidak tersentuh
    q_glGenVertexArrays = (decltype(q_glGenVertexArrays))dlsym(gl, "glGenVertexArrays");
    q_glBindVertexArray = (decltype(q_glBindVertexArray))dlsym(gl, "glBindVertexArray");
    return ok;
}

static const char* kVS =
    "attribute vec2 aPos; attribute vec2 aUV;\n"
    "uniform vec2 uScreen; varying vec2 vPos; varying vec2 vUV;\n"
    "void main(){ vPos = aPos; vUV = aUV;\n"
    "  gl_Position = vec4(aPos.x / uScreen.x * 2.0 - 1.0, 1.0 - aPos.y / uScreen.y * 2.0, 0.0, 1.0); }\n";
static const char* kFS =
    "precision mediump float;\n"
    "varying vec2 vPos; varying vec2 vUV;\n"
    "uniform vec4 uColor; uniform vec4 uRect; uniform float uRad; uniform float uMode; uniform sampler2D uTex;\n"
    "void main(){\n"
    "  float a;\n"
    "  if (uMode < 0.5) {\n"   // kotak sudut bulat (SDF), tepi halus 1 piksel
    "    vec2 q = abs(vPos - uRect.xy) - uRect.zw + uRad;\n"
    "    float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - uRad;\n"
    "    a = clamp(0.5 - d, 0.0, 1.0);\n"
    "  } else {\n"             // huruf dari atlas
    "    a = texture2D(uTex, vUV).a;\n"
    "  }\n"
    "  gl_FragColor = vec4(uColor.rgb, uColor.a * a);\n"
    "}\n";

static GLuint Compile(GLenum type, const char* src)
{
    GLuint s = q_glCreateShader(type);
    q_glShaderSource(s, 1, &src, nullptr);
    q_glCompileShader(s);
    GLint ok = 0; q_glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[512]; q_glGetShaderInfoLog(s, sizeof(log), nullptr, log); CmLog("Shader gagal: %s", log); return 0; }
    return s;
}

static unsigned char g_fontPix[FONT_W * FONT_H];

static bool CreateResources()
{
    GLuint vs = Compile(GL_VERTEX_SHADER, kVS), fs = Compile(GL_FRAGMENT_SHADER, kFS);
    if (!vs || !fs) return false;
    g_prog = q_glCreateProgram();
    q_glAttachShader(g_prog, vs); q_glAttachShader(g_prog, fs);
    q_glBindAttribLocation(g_prog, 0, "aPos");
    q_glBindAttribLocation(g_prog, 1, "aUV");
    q_glLinkProgram(g_prog);
    GLint ok = 0; q_glGetProgramiv(g_prog, GL_LINK_STATUS, &ok);
    if (!ok) { CmLog("Link program gagal"); return false; }
    u_screen = q_glGetUniformLocation(g_prog, "uScreen");
    u_color  = q_glGetUniformLocation(g_prog, "uColor");
    u_rect   = q_glGetUniformLocation(g_prog, "uRect");
    u_rad    = q_glGetUniformLocation(g_prog, "uRad");
    u_mode   = q_glGetUniformLocation(g_prog, "uMode");
    u_tex    = q_glGetUniformLocation(g_prog, "uTex");

    // Atlas font (RLE -> piksel)
    int p = 0;
    for (int i = 0; i + 1 < FONT_RLE_LEN && p < FONT_W * FONT_H; i += 2)
        for (int n = 0; n < kFontRLE[i] && p < FONT_W * FONT_H; n++) g_fontPix[p++] = kFontRLE[i + 1];

    GLint prevTex = 0, prevAlign = 4, prevActive = GL_TEXTURE0;
    q_glGetIntegerv(GL_ACTIVE_TEXTURE, &prevActive);
    q_glActiveTexture(GL_TEXTURE0);
    q_glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
    q_glGetIntegerv(GL_UNPACK_ALIGNMENT, &prevAlign);
    q_glGenTextures(1, &g_tex);
    q_glBindTexture(GL_TEXTURE_2D, g_tex);
    q_glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    q_glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, FONT_W, FONT_H, 0, GL_ALPHA, GL_UNSIGNED_BYTE, g_fontPix);
    q_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    q_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    q_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    q_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    q_glPixelStorei(GL_UNPACK_ALIGNMENT, prevAlign);
    q_glBindTexture(GL_TEXTURE_2D, prevTex);
    q_glActiveTexture(prevActive);

    GLint prevBuf = 0; q_glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuf);
    q_glGenBuffers(1, &g_vbo);
    g_vao = 0;
    if (q_glGenVertexArrays && q_glBindVertexArray) {
        GLint prevVao = 0; q_glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
        q_glGenVertexArrays(1, &g_vao);
        q_glBindVertexArray(g_vao);
        q_glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
        q_glEnableVertexAttribArray(0);
        q_glEnableVertexAttribArray(1);
        q_glVertexAttribPointer(0, 2, GL_FLOAT, 0, 16, (const void*)0);
        q_glVertexAttribPointer(1, 2, GL_FLOAT, 0, 16, (const void*)8);
        q_glBindVertexArray(prevVao);
    }
    q_glBindBuffer(GL_ARRAY_BUFFER, prevBuf);
    CmLog("Resource GL siap (VAO %s)", g_vao ? "ya" : "tidak");
    return true;
}

bool UI_InitGL()
{
    if (g_glFailed) return false;
    if (!g_glLoaded) {
        if (!LoadGLFuncs()) { g_glFailed = true; return false; }
        g_glLoaded = true;
    }
    if (!g_glReady) {
        if (!CreateResources()) { g_glFailed = true; return false; }
        g_glReady = true;
    }
    return true;
}

void UI_ResetGL() { g_glReady = false; }

// ============================ Model item ============================
// K_HEADER = judul bagian, K_SLIDER = penggeser angka (lokal lewat fval, atau pengaturan shader C_SH+i)
enum { K_ACTION, K_TOGGLE, K_CHOICE, K_CHOICE_BTN, K_LABEL, K_HEADER, K_SLIDER };

struct Item {
    unsigned char kind; unsigned short id;
    const char* label;
    const char* const* ch; int nch; int sel;
    const int* values;      // nilai yang dikirim per pilihan (nullptr = indeks)
    const char* btn;        // teks tombol (aksi / pilihan+tombol)
    double flash;           // waktu disentuh (animasi)
    float* fval = nullptr;  // penggeser lokal
    float fmin = 0, fmax = 1, fstep = 0.1f;
    const char* unit = "";
};

#define N(a) (int)(sizeof(a) / sizeof(a[0]))
#define GC(i) (unsigned short)C_GAMECHEAT(i)
#define HDR(t)                { K_HEADER, C_INFO, t, nullptr, 0, 0, nullptr, nullptr, 0 }
#define INF(t)                { K_LABEL, C_INFO, t, nullptr, 0, 0, nullptr, nullptr, 0 }
#define ACT(id, t, b)         { K_ACTION, (unsigned short)(id), t, nullptr, 0, 0, nullptr, b, 0 }
#define TOG(id, t)            { K_TOGGLE, (unsigned short)(id), t, nullptr, 0, 0, nullptr, nullptr, 0 }
#define CHO(id, t, c, n, s, v) { K_CHOICE, (unsigned short)(id), t, c, n, s, v, nullptr, 0 }
#define CHB(id, t, c, n, s, v, b) { K_CHOICE_BTN, (unsigned short)(id), t, c, n, s, v, b, 0 }

static const char* const kWanted[] = { "0 bintang", "1 bintang", "2 bintang", "3 bintang", "4 bintang", "5 bintang", "6 bintang" };
static const char* const kMoneyNames[] = { "+$10.000", "+$100.000", "+$1.000.000", "+$10.000.000" };
static const int kMoneyVals[] = { 10000, 100000, 1000000, 10000000 };
static const char* kHourNames[24];
static char kHourBuf[24][8];
static const char* kWeatherList[24];        // "Normal" + 23 cuaca game
static int kWeatherIds[24];
static const char* const kSpeedNames[] = { "0.25x", "0.5x", "0.75x", "Normal", "1.5x", "2x" };
static const int kSpeedVals[] = { 25, 50, 75, 100, 150, 200 };
static const char* const kTrafficNames[] = { "Kosong", "Sepi", "Normal", "Ramai", "Padat" };
static const int kTrafficVals[] = { 0, 50, 100, 200, 300 };
static char  g_skinBuf[300][40];
static const char* g_skinNames[300];
static int   g_skinVals[300], g_skinN = 0;
static char  g_colBuf[128][12];
static const char* g_colNames[128];
static const char* g_wName[64]; static int g_wVal[64];
static const char* g_vName[256]; static int g_vVal[256];

static const char* const kBodyNames[] = { "Kurus", "Gemuk", "Berotot", "Gemuk & berotot" };
static const char* g_statLvlNames[5]; static char g_statLvlBuf[5][8]; static int g_statLvlVals[5];
static const char* const kDoorNames[] = { "Buka semua", "Tutup & perbaiki", "Copot semua" };
static const char* const kLightNames[] = { "Normal", "Paksa mati", "Paksa nyala" };
static const char* const kCarSpeedNames[] = { "Berhenti", "50 km/j", "100 km/j", "150 km/j", "200 km/j", "300 km/j" };
static const int kCarSpeedVals[] = { 0, 50, 100, 150, 200, 300 };
static const char* const kCarHealthNames[] = { "250 (berasap)", "650", "1000 (normal)", "2500", "10000" };
static const int kCarHealthVals[] = { 250, 650, 1000, 2500, 10000 };
static const char* const kDirtNames[] = { "Bersih", "Sedikit", "Kotor", "Sangat kotor" };
static const int kDirtVals[] = { 0, 5, 10, 15 };
static const char* const kRadiusNames[] = { "10 m", "25 m", "50 m", "100 m", "200 m" };
static const int kRadiusVals[] = { 10, 25, 50, 100, 200 };
static const char* const kPaintNames[] = { "Tanpa", "Paintjob 1", "Paintjob 2", "Paintjob 3" };
static const int kPaintVals[] = { -1, 0, 1, 2 };
static const char* kMinuteNames[12]; static char kMinuteBuf[12][8];
static const char* const kPedDensNames[] = { "Kosong", "Sepi", "Normal", "Ramai", "Padat" };
static const int kPedDensVals[] = { 0, 50, 100, 200, 300 };
static const char* g_missionNames[kMissionCount]; static int g_missionIds[kMissionCount];
static const char* g_cutNames[kCutsceneCount];
static const char* g_animGroupNames[kAnimGroupCount];
static int g_animIdx[(int)(sizeof(kAnimNames) / sizeof(kAnimNames[0]))];

// daftar dari game (pakaian, tuning): disalin dari backend saat versinya berubah
static char g_dlBuf[DL_COUNT][DL_MAX][DL_NAMELEN];
static const char* g_dlNames[DL_COUNT][DL_MAX];
static int g_dlVals[DL_COUNT][DL_MAX];
static unsigned g_dlVer[DL_COUNT];

// ---------------------------------------------------------------- kategori
static Item tabPlayer[] = {
    HDR("Kesehatan"),
    ACT(GC(GC_HESOYAM), "Darah, armor & $250rb", "Pakai"),
    ACT(C_HEALTHFULL, "Isi darah penuh", "Isi"),
    ACT(C_ARMOURFULL, "Isi armor penuh", "Isi"),
    TOG(C_REGEN, "Darah terisi sendiri"),
    TOG(GC(GC_GOD), "Kebal peluru"),
    TOG(GC(GC_SCUBA), "Napas tak terbatas"),
    TOG(GC(GC_NOHUNGER), "Tidak pernah lapar"),
    ACT(GC(GC_SUICIDE), "Bunuh diri", "Pakai"),
    HDR("Kemampuan"),
    TOG(C_NOTIRED, "Lari tanpa lelah"),
    ACT(GC(GC_STAMINA), "Stamina maksimal", "Pakai"),
    TOG(GC(GC_MEGAJUMP), "Lompat super"),
    TOG(GC(GC_MEGAPUNCH), "Pukulan super"),
    TOG(C_INVIS, "Tak terlihat"),
    TOG(C_DRUNK, "Mabuk"),
    TOG(C_NOCONTROL, "Matikan kendali pemain"),
    HDR("Polisi"),
    CHO(C_WANTED, "Tingkat dicari", kWanted, N(kWanted), 0, nullptr),
    TOG(C_LOCKWANTED, "Kunci tingkat dicari"),
    TOG(GC(GC_NEVERWANTED), "Tidak pernah dicari"),
    HDR("Uang & statistik"),
    CHB(C_MONEY, "Uang", kMoneyNames, N(kMoneyNames), 1, kMoneyVals, "Tambah"),
    CHO(C_STATSEL, "Statistik", kStatNames, STAT_COUNT, 0, nullptr),
    CHB(C_STATVAL, "Nilai", g_statLvlNames, 5, 4, g_statLvlVals, "Atur"),
};
static Item tabLook[] = {
    HDR("Skin"),
    CHB(C_SKIN, "Skin", nullptr, 0, 0, nullptr, "Pakai"),
    ACT(C_SKIN, "Kembali ke CJ", "Pakai"),
    HDR("Pakaian (skin CJ)"),
    CHO(C_CLOTHPART, "Bagian", kClothPartNames, CLOTH_PART_COUNT, 0, nullptr),
    CHB(C_CLOTHITEM, "Item", nullptr, 0, 0, nullptr, "Pakai"),
    ACT(C_CLOTHREMOVE, "Lepas bagian ini", "Lepas"),
    ACT(C_CLOTHREMALL, "Lepas semua pakaian", "Lepas"),
    HDR("Tubuh (skin CJ)"),
    CHB(C_BODY, "Bentuk", kBodyNames, N(kBodyNames), 2, nullptr, "Pakai"),
};
static Item tabWeapon[] = {
    HDR("Ambil"),
    CHO(C_WEAPCAT, "Jenis", kWeapCatNames, WC_COUNT, WC_PISTOL, nullptr),
    CHB(C_GIVEWEAP, "Senjata", g_wName, 0, 0, g_wVal, "Ambil"),
    ACT(GC(GC_WEAPON1), "Paket 1 (geng)", "Ambil"),
    ACT(GC(GC_WEAPON2), "Paket 2 (profesional)", "Ambil"),
    ACT(GC(GC_WEAPON3), "Paket 3 (berat)", "Ambil"),
    ACT(GC(GC_WEAPON4), "Paket 4 (minigun)", "Ambil"),
    ACT(GC(GC_JETPACK), "Jetpack", "Ambil"),
    ACT(GC(GC_PARACHUTE), "Parasut", "Ambil"),
    HDR("Amunisi"),
    TOG(GC(GC_INFAMMO), "Amunisi tak terbatas"),
    ACT(C_FILLAMMO, "Isi peluru senjata di tangan", "Isi"),
    TOG(C_FASTRELOAD, "Tanpa isi ulang"),
    HDR("Kemampuan senjata"),
    TOG(C_HUGEDMG, "Kerusakan x10"),
    TOG(C_LONGRANGE, "Jangkauan jauh"),
    TOG(C_NOSPREAD, "Tepat sasaran"),
    TOG(C_MOVEAIM, "Jalan sambil bidik & tembak"),
    TOG(C_DUAL, "Dua tangan (pistol, Uzi, Tec-9)"),
    TOG(GC(GC_DRIVEBY), "Bidik bebas saat menyetir"),
    HDR("Buang"),
    ACT(C_REMOVEWEAP, "Senjata di tangan", "Buang"),
    ACT(C_REMOVEALLWEAP, "Semua senjata", "Hapus"),
};
static Item tabVehicle[] = {
    HDR("Spawn"),
    CHO(C_VEHCAT, "Jenis", kVehCatNames, VC_COUNT, VC_CAR, nullptr),
    CHB(C_SPAWN, "Model", g_vName, 0, 0, g_vVal, "Buat"),
    TOG(C_SPAWNDRIVER, "Langsung jadi pengemudi"),
    TOG(C_SPAWNAIR, "Pesawat & heli muncul di udara"),
    HDR("Naik"),
    ACT(C_ENTERNEAR, "Masuk kendaraan terdekat", "Masuk"),
    ACT(C_PASSENGER, "Jadi penumpang (di depanmu)", "Naik"),
    ACT(C_SWITCHSEAT, "Pindah kursi", "Pindah"),
    HDR("Kendaraan yang dinaiki"),
    ACT(C_REPAIR, "Perbaiki (+ isi darah)", "Pakai"),
    ACT(C_FLIP, "Tegakkan", "Pakai"),
    TOG(C_NODMG, "Tanpa kerusakan"),
    TOG(C_STAYBIKE, "Tidak jatuh dari motor"),
    TOG(C_ENGINE, "Mesin menyala"),
    CHO(C_LIGHTS, "Lampu", kLightNames, N(kLightNames), 0, nullptr),
    TOG(C_LOCKDOOR, "Kunci pintu"),
    CHB(C_DOORS, "Pintu", kDoorNames, N(kDoorNames), 0, nullptr, "Pakai"),
    TOG(C_CARINVIS, "Tak terlihat"),
    CHB(C_CARHEALTH, "Kondisi", kCarHealthNames, N(kCarHealthNames), 2, kCarHealthVals, "Atur"),
    CHB(C_DIRT, "Kotoran", kDirtNames, N(kDirtNames), 0, kDirtVals, "Atur"),
    CHB(C_CARSPEED, "Laju", kCarSpeedNames, N(kCarSpeedNames), 2, kCarSpeedVals, "Pakai"),
    TOG(C_LOCKSPEED, "Kunci laju"),
    HDR("Semua kendaraan"),
    TOG(GC(GC_NITRO), "Nitro di semua mobil"),
    TOG(GC(GC_HANDLING), "Handling sempurna"),
    TOG(GC(GC_CARSFLY), "Mobil bisa terbang"),
    TOG(GC(GC_BOATSFLY), "Perahu bisa terbang"),
    TOG(GC(GC_CARSWATER), "Mobil jalan di atas air"),
    ACT(GC(GC_BLOWUP), "Ledakkan semua mobil", "Pakai"),
    CHB(C_DELVEH, "Hapus mobil sekitar", kRadiusNames, N(kRadiusNames), 1, kRadiusVals, "Hapus"),
};
static Item tabTuning[] = {
    INF("Naik mobil dulu; daftar mengikuti mobilnya."),
    HDR("Komponen"),
    CHO(C_MODCAT, "Bagian", nullptr, 0, 0, nullptr),
    CHB(C_MODITEM, "Mod", nullptr, 0, 0, nullptr, "Pasang"),
    ACT(C_MODREMOVE, "Lepas mod bagian ini", "Lepas"),
    ACT(C_MODCLEAR, "Lepas semua mod & paintjob", "Lepas"),
    HDR("Cat"),
    CHB(C_PAINTJOB, "Paintjob", kPaintNames, N(kPaintNames), 1, kPaintVals, "Pakai"),
    CHB(C_COLOR1, "Warna 1", g_colNames, 128, 1, nullptr, "Cat"),
    CHB(C_COLOR2, "Warna 2", g_colNames, 128, 1, nullptr, "Cat"),
};
static Item tabMission[] = {
    HDR("Misi cerita"),
    CHB(C_MISSION, "Misi", g_missionNames, kMissionCount, 0, g_missionIds, "Mulai"),
    INF("Syarat: tidak sedang misi & tidak di kendaraan."),
    ACT(C_FAILMISSION, "Gagalkan misi sekarang", "Gagal"),
    TOG(C_FREEZETIMER, "Bekukan timer misi"),
    HDR("Cutscene"),
    CHB(C_CUTSCENE, "Cutscene", g_cutNames, kCutsceneCount, 0, nullptr, "Putar"),
    ACT(C_STOPCUT, "Hentikan cutscene", "Stop"),
    HDR("Simpan"),
    ACT(C_SAVEGAME, "Buka menu simpan game", "Buka"),
};
static Item tabStyle[] = {
    HDR("Gaya"),
    CHB(C_WALKSTYLE, "Gaya jalan", kWalkNames, WALK_COUNT, 0, nullptr, "Pakai"),
    CHB(C_FIGHTSTYLE, "Bertarung", kFightNames, N(kFightNames), 1, kFightVals, "Pakai"),
    HDR("Animasi"),
    CHO(C_ANIMGROUP, "Grup (IFP)", g_animGroupNames, kAnimGroupCount, 0, nullptr),
    CHB(C_ANIM, "Animasi", nullptr, 0, 0, nullptr, "Putar"),
    TOG(C_ANIMLOOP, "Berulang"),
    ACT(C_ANIMSTOP, "Hentikan animasi", "Stop"),
};
static Item tabWorld[] = {
    HDR("Waktu"),
    CHO(C_HOUR, "Jam", kHourNames, 24, 12, nullptr),
    CHO(C_MINUTE, "Menit", kMinuteNames, 12, 0, nullptr),
    TOG(C_FREEZE, "Bekukan waktu"),
    TOG(C_SYNCTIME, "Ikuti jam HP"),
    CHO(C_SPEED, "Kecepatan game", kSpeedNames, N(kSpeedNames), 3, kSpeedVals),
    HDR("Cuaca"),
    CHO(C_WEATHER, "Cuaca", kWeatherList, 24, 0, kWeatherIds),
    HDR("Kota"),
    CHO(C_TRAFFIC, "Lalu lintas mobil", kTrafficNames, N(kTrafficNames), 2, kTrafficVals),
    CHO(C_PEDDENS, "Pejalan kaki", kPedDensNames, N(kPedDensNames), 2, kPedDensVals),
    ACT(C_KILLPEDS, "Bunuh semua warga", "Pakai"),
    CHB(C_DELPEDS, "Hapus warga sekitar", kRadiusNames, N(kRadiusNames), 2, kRadiusVals, "Hapus"),
};
static Item tabVisual[] = {
    HDR("Antarmuka game"),
    TOG(C_HUD, "HUD"),
    TOG(C_RADAR, "Radar"),
    HDR("Efek kamera"),
    TOG(C_NIGHTVIS, "Penglihatan malam"),
    TOG(C_INFRARED, "Inframerah (panas)"),
    TOG(C_CCTV, "Kamera CCTV"),
    TOG(C_HEATHAZE, "Udara panas"),
    TOG(C_DARKNESS, "Filter gelap"),
    HDR("Lainnya"),
    ACT(C_CREDITS, "Putar kredit game", "Putar"),
};
// lokasi: nilai = indeks tabel lokasi di main.cpp (kTpPlaces)
static const char* const kPlaceNames[] = { "Grove St (LS)", "Pershing (LS)", "Downtown LS", "Vinewood", "Chinatown SF",
                                           "Downtown SF", "The Strip LV", "Caligula's", "Four Dragons", "Old Strip LV" };
static const char* const kSlotNames[] = { "Slot 1", "Slot 2", "Slot 3", "Slot 4", "Slot 5" };
static Item tabTeleport[] = {
    HDR("Tujuan"),
    ACT(C_TP_WAYPOINT, "Ke tanda di peta", "Pergi"),
    CHB(C_TP_PLACE, "Lokasi", kPlaceNames, N(kPlaceNames), 6, nullptr, "Pergi"),
    HDR("Posisi tersimpan"),
    CHB(C_TP_SAVE, "Simpan ke", kSlotNames, N(kSlotNames), 0, nullptr, "Simpan"),
    CHB(C_TP_LOAD, "Pergi ke", kSlotNames, N(kSlotNames), 0, nullptr, "Pergi"),
};
// Cheat game: baris 0 = kategori, sisanya cheat bawaan game di kategori itu (diisi ulang)
static Item g_cheatItems[2 + 100] = {
    CHO(C_CHEATCAT, "Kategori", kCheatCatNames, CC_COUNT, CC_PLAYER, nullptr),
};
// Shader (SA Core Patch): dibangun dari API pengaturan
static Item g_shItems[C_SH_MAX + 16];
// Menu
static float g_scaleEdit = 1.0f;   // ukuran diterapkan saat jari dilepas
static Item tabMenu[] = {
    HDR("Jendela"),
    TOG(C_UI_FULL, "Layar penuh"),
    ACT(C_UI_RESET, "Kembalikan posisi & ukuran", "Atur ulang"),
    { K_SLIDER, C_UI_SCALE, "Ukuran huruf & tombol", nullptr, 0, 0, nullptr, nullptr, 0, &g_scaleEdit, 0.6f, 1.6f, 0.05f, "x" },
    { K_SLIDER, C_UI_OPACITY, "Ketebalan panel", nullptr, 0, 0, nullptr, nullptr, 0, &g_ui.opacity, 0.5f, 1.0f, 0.02f, "" },
    INF("Geser judul = pindah. Sudut kanan bawah = ubah ukuran."),
    INF("Ketuk dua kali judul = layar penuh."),
};

struct Tab { const char* name; Item* items; int count; float scroll; };
static Tab g_tabs[] = {
    { "Pemain", tabPlayer, N(tabPlayer), 0 },
    { "Penampilan", tabLook, N(tabLook), 0 },
    { "Senjata", tabWeapon, N(tabWeapon), 0 },
    { "Kendaraan", tabVehicle, N(tabVehicle), 0 },
    { "Modifikasi", tabTuning, N(tabTuning), 0 },
    { "Misi", tabMission, N(tabMission), 0 },
    { "Animasi", tabStyle, N(tabStyle), 0 },
    { "Dunia", tabWorld, N(tabWorld), 0 },
    { "Efek layar", tabVisual, N(tabVisual), 0 },
    { "Teleport", tabTeleport, N(tabTeleport), 0 },
    { "Cheat game", g_cheatItems, 1, 0 },
    { "Shader", g_shItems, 0, 0 },
    { "Menu", tabMenu, N(tabMenu), 0 },
};
static const int kTabCount = N(g_tabs);
enum { TAB_CHEAT = 10, TAB_SHADER = 11, TAB_MENU = 12 };
static_assert(N(g_tabs) == TAB_MENU + 1, "urutan kategori");

static Item* FindItem(Item* items, int n, int id)
{
    for (int i = 0; i < n; i++) if (items[i].id == id && items[i].kind != K_HEADER && items[i].kind != K_LABEL) return &items[i];
    return nullptr;
}
#define ITEM(tab, id) FindItem(tab, N(tab), id)

static int ItemValue(const Item& it) { return it.values ? it.values[it.sel] : it.sel; }

static void BuildWeaponList(int cat)
{
    Item& it = *ITEM(tabWeapon, C_GIVEWEAP);
    int n = 0;
    for (int i = 0; i < kWeaponCount && n < 64; i++)
        if (kWeapons[i].cat == cat) { g_wName[n] = kWeapons[i].name; g_wVal[n] = kWeapons[i].type; n++; }
    it.nch = n; it.sel = 0;
}

static void BuildVehicleList(int cat)
{
    Item& it = *ITEM(tabVehicle, C_SPAWN);
    int n = 0;
    for (int i = 0; i < kVehicleCount && n < 256; i++)
        if (kVehicles[i].cat == cat) { g_vName[n] = kVehicles[i].name; g_vVal[n] = kVehicles[i].id; n++; }
    it.nch = n; it.sel = 0;
}

// Cheat game: baris 1.. = cheat di kategori ("Yang aktif" dibangun ulang tiap frame)
static void BuildCheatList(int cat)
{
    Tab& t = g_tabs[TAB_CHEAT];
    int n = 1;
    for (int i = 0; i < 100; i++) {
        bool in = cat == CC_ACTIVE ? (kCheats[i].toggle && Backend_GetToggle(C_GAMECHEAT(i))) : kCheats[i].cat == cat;
        if (!in) continue;
        Item& it = g_cheatItems[n++];
        double fl = (it.id == C_GAMECHEAT(i)) ? it.flash : 0;
        it = { (unsigned char)(kCheats[i].toggle ? K_TOGGLE : K_ACTION), (unsigned short)C_GAMECHEAT(i), kCheats[i].label,
               nullptr, 0, 0, nullptr, "Pakai", fl };
    }
    if (n == 1) g_cheatItems[n++] = INF("Belum ada cheat yang menyala");
    t.count = n;
}

static void BuildStatLevels(int statSel)
{
    int stat = kStatIds[statSel < 0 || statSel >= STAT_COUNT ? 0 : statSel];
    for (int l = 0; l < 5; l++) {
        snprintf(g_statLvlBuf[l], sizeof(g_statLvlBuf[0]), "%d", (int)StatLevelValue(stat, l));
        g_statLvlNames[l] = g_statLvlBuf[l]; g_statLvlVals[l] = stat * 100 + l;
    }
}

static void BuildAnimList(int g)
{
    Item& it = *ITEM(tabStyle, C_ANIM);
    if (g < 0 || g >= kAnimGroupCount) { it.nch = 0; return; }
    it.ch = &kAnimNames[kAnimGroups[g].first];
    it.values = &g_animIdx[kAnimGroups[g].first];
    it.nch = kAnimGroups[g].count; it.sel = 0;
}

static void SyncDynList(int list, Item* it, bool keepValue)
{
    if (!it) return;
    int n = 0, oldVal = (it->nch > 0 && it->values) ? it->values[it->sel] : -999999;
    unsigned v = Backend_DynList(list, g_dlVer[list], g_dlBuf[list], g_dlVals[list], &n);
    if (v == g_dlVer[list]) return;
    g_dlVer[list] = v;
    if (n < 0) n = 0; if (n > DL_MAX) n = DL_MAX;
    for (int i = 0; i < n; i++) { g_dlBuf[list][i][DL_NAMELEN - 1] = 0; g_dlNames[list][i] = g_dlBuf[list][i]; }
    it->ch = g_dlNames[list]; it->values = g_dlVals[list]; it->nch = n; it->sel = 0;
    if (keepValue) for (int i = 0; i < n; i++) if (g_dlVals[list][i] == oldVal) { it->sel = i; break; }
}

static void SyncDynLists()
{
    SyncDynList(DL_CLOTHES, ITEM(tabLook, C_CLOTHITEM), false);
    SyncDynList(DL_MODCATS, ITEM(tabTuning, C_MODCAT), true);
    SyncDynList(DL_MODITEMS, ITEM(tabTuning, C_MODITEM), true);
}

// ---------------------------------------------------------------- tab Shader
static char g_shStatus[160];
static int  g_shState = -1, g_shCount = -1, g_shGroupSel = 0, g_shBuiltGroup = -1;
static const char* g_shGroups[16]; static char g_shGroupBuf[16][48]; static int g_shGroupN = 0;
static char g_shLabel[C_SH_MAX][80];

static void BuildShaderTab(bool force)
{
    char msg[160];
    int st = Backend_ShaderStatus(msg, sizeof(msg));
    int cnt = st == 2 ? Backend_ShaderCount() : 0;
    if (cnt > C_SH_MAX) cnt = C_SH_MAX;
    if (!force && st == g_shState && cnt == g_shCount && g_shGroupSel == g_shBuiltGroup) return;
    g_shState = st; g_shCount = cnt; g_shBuiltGroup = g_shGroupSel;
    snprintf(g_shStatus, sizeof(g_shStatus), "%s", msg);
    Tab& t = g_tabs[TAB_SHADER];
    int n = 0;
    g_shItems[n++] = INF(g_shStatus);
    if (st != 2) {
        g_shItems[n++] = ACT(C_SH_RETRY, "Cari SA Core Patch lagi", "Cari");
        t.count = n;
        return;
    }
    // kelompok (urutan pertama muncul)
    g_shGroupN = 0;
    for (int i = 0; i < cnt; i++) {
        ShaderSettingInfo inf;
        if (!Backend_ShaderInfo(i, &inf)) continue;
        bool seen = false;
        for (int g = 0; g < g_shGroupN; g++) if (!strcmp(g_shGroupBuf[g], inf.group)) seen = true;
        if (!seen && g_shGroupN < 16) { snprintf(g_shGroupBuf[g_shGroupN], 48, "%s", inf.group); g_shGroups[g_shGroupN] = g_shGroupBuf[g_shGroupN]; g_shGroupN++; }
    }
    if (g_shGroupSel >= g_shGroupN) g_shGroupSel = 0;
    g_shItems[n++] = CHO(C_SH_GROUP, "Bagian", g_shGroups, g_shGroupN, g_shGroupSel, nullptr);
    g_shItems[n++] = INF("Berubah langsung. * = berlaku setelah game dibuka ulang.");
    g_shItems[n++] = HDR(g_shGroupN ? g_shGroups[g_shGroupSel] : "");
    for (int i = 0; i < cnt; i++) {
        ShaderSettingInfo inf;
        if (!Backend_ShaderInfo(i, &inf) || !g_shGroupN || strcmp(inf.group, g_shGroups[g_shGroupSel])) continue;
        snprintf(g_shLabel[i], sizeof(g_shLabel[0]), "%s%s", inf.label, inf.restart ? " *" : "");
        Item it = { (unsigned char)(inf.type == 0 ? K_TOGGLE : K_SLIDER), (unsigned short)(C_SH + i), g_shLabel[i],
                    nullptr, 0, 0, nullptr, nullptr, 0 };
        it.fmin = inf.minv; it.fmax = inf.maxv; it.fstep = inf.step; it.unit = inf.unit;
        g_shItems[n++] = it;
    }
    g_shItems[n++] = HDR("Simpan");
    g_shItems[n++] = ACT(C_SH_SAVE, "Simpan ke SACorePatch.ini", "Simpan");
    g_shItems[n++] = ACT(C_SH_RESET, "Nilai bawaan (bagian ini)", "Reset");
    t.count = n;
}

// Item kategori diganti -> daftar di bawahnya ikut diganti
static void OnLocalChange(Item& it)
{
    if (it.id == C_WEAPCAT) BuildWeaponList(it.sel);
    else if (it.id == C_VEHCAT) BuildVehicleList(it.sel);
    else if (it.id == C_CHEATCAT) { BuildCheatList(it.sel); g_tabs[TAB_CHEAT].scroll = 0; }
    else if (it.id == C_STATSEL) BuildStatLevels(it.sel);
    else if (it.id == C_ANIMGROUP) BuildAnimList(it.sel);
    else if (it.id == C_SH_GROUP) { g_shGroupSel = it.sel; BuildShaderTab(false); }
}

static bool ToggleState(int id)
{
    if (id == C_UI_FULL) return g_ui.fullscreen;
    return Backend_GetToggle(id);
}

static bool ItemAvailable(const Item& it)
{
    if (it.kind == K_LABEL || it.kind == K_HEADER) return false;
    if (IsLocalItem(it.id)) return true;
    if (it.id == C_SH_SAVE || it.id == C_SH_RESET || it.id == C_SH_RETRY) return true;
    return Backend_Available(it.id);
}

// ============================ State UI ============================
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static bool  g_open = false;
static bool  g_active = false;          // overlay sedang tampil (sedang main)
static int   g_W = 0, g_H = 0;          // ukuran layar terakhir (dari render)
static char  g_toast[128];
static double g_toastT = -100;
static float g_sideScroll = 0;          // gulir daftar kategori
// pemilih (daftar pilihan layar penuh di area isi)
static int   g_pickTab = -1, g_pickIdx = -1;
static float g_pickScroll = 0;

static double Now()
{
    timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

void UI_SetOpen(bool open) { pthread_mutex_lock(&g_lock); g_open = open; pthread_mutex_unlock(&g_lock); }
void UI_ToggleOpen() { pthread_mutex_lock(&g_lock); g_open = !g_open; pthread_mutex_unlock(&g_lock); }
bool UI_IsOpen() { return g_open; }

void UI_Toast(const char* fmt, ...)
{
    char buf[128];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    pthread_mutex_lock(&g_lock);
    memcpy(g_toast, buf, sizeof(g_toast));
    g_toastT = Now();
    pthread_mutex_unlock(&g_lock);
}
static void ToastLocked(const char* s) { snprintf(g_toast, sizeof(g_toast), "%s", s); g_toastT = Now(); }

// ============================ Tata letak ============================
struct Rc {
    float x, y, w, h;
    bool in(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

struct Layout {
    float u;
    Rc win, title, body, side, content, grip;
    Rc bClose, bFull, bMin;
    bool sideMode;
    float btnR, btnX, btnY;
};

static float TextW(float size, const char* s);

static float Clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

static Layout MakeLayout(int W, int H)
{
    Layout L;
    float base = (float)(W < H ? W : H);
    float u = base / 720.0f * g_ui.scale;
    L.u = u;
    float minW = 380 * u, minH = 260 * u;
    if (minW > W) minW = (float)W;
    if (minH > H) minH = (float)H;
    float titleH = 62 * u;
    if (g_ui.fullscreen && !g_ui.collapsed) L.win = { 0, 0, (float)W, (float)H };
    else {
        float w = g_ui.winW > 0 ? g_ui.winW * W : (900 * u < W - 40 * u ? 900 * u : W - 40 * u);
        float h = g_ui.winH > 0 ? g_ui.winH * H : H - 40 * u;
        w = Clampf(w, minW, (float)W); h = Clampf(h, minH, (float)H);
        if (g_ui.collapsed) { h = titleH; if (w > 420 * u) w = 420 * u; }
        float x = g_ui.winX >= 0 ? g_ui.winX * W : (W - w) * 0.5f;
        float y = g_ui.winY >= 0 ? g_ui.winY * H : (H - h) * 0.5f;
        x = Clampf(x, 0, W - w); y = Clampf(y, 0, H - h);
        L.win = { x, y, w, h };
    }
    L.title = { L.win.x, L.win.y, L.win.w, titleH };
    float bs = 44 * u, by = L.win.y + (titleH - bs) * 0.5f, bx = L.win.x + L.win.w - 12 * u - bs;
    L.bClose = { bx, by, bs, bs }; bx -= bs + 8 * u;
    L.bFull  = { bx, by, bs, bs }; bx -= bs + 8 * u;
    L.bMin   = { bx, by, bs, bs };
    L.body = { L.win.x, L.win.y + titleH, L.win.w, L.win.h - titleH };
    L.sideMode = L.win.w >= 600 * u;
    if (L.sideMode) {
        float sw = L.win.w * 0.27f; sw = Clampf(sw, 170 * u, 230 * u);
        L.side = { L.body.x, L.body.y, sw, L.body.h };
        L.content = { L.body.x + sw, L.body.y, L.body.w - sw, L.body.h };
    } else {
        L.side = { L.body.x, L.body.y, L.body.w, 58 * u };   // baris kategori mendatar
        L.content = { L.body.x, L.body.y + 58 * u, L.body.w, L.body.h - 58 * u };
    }
    L.grip = { L.win.x + L.win.w - 44 * u, L.win.y + L.win.h - 44 * u, 44 * u, 44 * u };
    L.btnR = 40 * u * 0.9f + 4 * u;
    L.btnX = g_ui.btnX * W; L.btnY = g_ui.btnY * H;
    return L;
}

// kategori ke-i: kotak di daftar samping / baris mendatar (sudah memperhitungkan gulir)
static Rc CatRect(const Layout& L, int i)
{
    float u = L.u;
    if (L.sideMode) {
        float h = 44 * u;
        return { L.side.x + 10 * u, L.side.y + 8 * u + i * (h + 2 * u) - g_sideScroll, L.side.w - 20 * u, h };
    }
    float x = L.side.x + 10 * u - g_sideScroll;
    for (int k = 0; k < i; k++) x += TextW(21 * u, g_tabs[k].name) + 34 * u + 8 * u;
    return { x, L.side.y + 8 * u, TextW(21 * u, g_tabs[i].name) + 34 * u, 42 * u };
}
static float CatExtent(const Layout& L)
{
    float u = L.u;
    if (L.sideMode) return 16 * u + kTabCount * (46 * u) - 2 * u;
    float w = 20 * u;
    for (int k = 0; k < kTabCount; k++) w += TextW(21 * u, g_tabs[k].name) + 42 * u;
    return w - 8 * u;
}
static void ClampSide(const Layout& L)
{
    float ext = CatExtent(L), view = L.sideMode ? L.side.h : L.side.w;
    float mx = ext - view; if (mx < 0) mx = 0;
    g_sideScroll = Clampf(g_sideScroll, 0, mx);
}

// tinggi tiap item
static float ItemH(const Layout& L, const Item& it, bool first)
{
    float u = L.u;
    switch (it.kind) {
    case K_HEADER: return (first ? 34 : 50) * u;
    case K_LABEL:  return 46 * u;
    case K_SLIDER: return 88 * u;
    default:       return 68 * u;
    }
}
// posisi isi (relatif atas daftar, tanpa gulir)
static float ItemY(const Layout& L, const Tab& t, int idx, float* h)
{
    float y = 10 * L.u;
    for (int i = 0; i < t.count; i++) {
        float ih = ItemH(L, t.items[i], i == 0);
        if (i == idx) { if (h) *h = ih; return y; }
        y += ih;
    }
    if (h) *h = 0;
    return y + 16 * L.u;
}
static float ContentHeight(const Layout& L, const Tab& t) { return ItemY(L, t, t.count, nullptr); }
static void ClampScroll(const Layout& L, Tab& t)
{
    float mx = ContentHeight(L, t) - L.content.h; if (mx < 0) mx = 0;
    t.scroll = Clampf(t.scroll, 0, mx);
}

// kartu: baris-baris di antara dua judul berada dalam satu kotak
static Rc CardX(const Layout& L) { return { L.content.x + 14 * L.u, 0, L.content.w - 28 * L.u, 0 }; }

struct RowParts { Rc row, action, sw, pill, left, right, value, button, minus, plus, track; };

static RowParts RowGeom(const Layout& L, const Item& it, float y, float h)
{
    float u = L.u;
    Rc card = CardX(L);
    RowParts r;
    memset(&r, 0, sizeof(r));
    r.row = { card.x, y, card.w, h };
    float right = card.x + card.w - 14 * u, cy = y + h * 0.5f;
    float bw = it.btn ? TextW(20 * u, it.btn) + 40 * u : 0; if (bw && bw < 92 * u) bw = 92 * u;
    r.action = { right - bw, cy - 22 * u, bw, 44 * u };
    r.sw = { right - 64 * u, cy - 18 * u, 64 * u, 36 * u };
    if (it.kind == K_CHOICE || it.kind == K_CHOICE_BTN) {
        float pr = right;
        if (it.kind == K_CHOICE_BTN) { r.button = r.action; pr = r.action.x - 10 * u; }
        float labEnd = card.x + 18 * u + TextW(22 * u, it.label) + 18 * u;
        float pw = pr - labEnd;
        if (pw > 360 * u) pw = 360 * u;
        if (pw < 170 * u) pw = (pr - card.x - 18 * u - 90 * u) < 170 * u ? pr - card.x - 18 * u - 90 * u : 170 * u;
        if (pw < 120 * u) pw = 120 * u;
        r.pill = { pr - pw, cy - 22 * u, pw, 44 * u };
        r.left = { r.pill.x, r.pill.y, 42 * u, 44 * u };
        r.right = { r.pill.x + pw - 42 * u, r.pill.y, 42 * u, 44 * u };
        r.value = { r.pill.x + 42 * u, r.pill.y, pw - 84 * u, 44 * u };
    }
    if (it.kind == K_SLIDER) {
        float ty = y + h - 30 * u;
        r.minus = { card.x + 14 * u, ty - 18 * u, 36 * u, 36 * u };
        r.plus = { right - 36 * u, ty - 18 * u, 36 * u, 36 * u };
        r.track = { r.minus.x + 36 * u + 16 * u, ty - 3 * u, r.plus.x - 16 * u - (r.minus.x + 52 * u), 6 * u };
    }
    return r;
}

// ============================ Gambar ============================
struct Col { float r, g, b, a; };
static const Col cPanel  = { 0.07f, 0.075f, 0.09f, 0.94f };
static const Col cSide   = { 0, 0, 0, 0.22f };
static const Col cCard   = { 1, 1, 1, 0.045f };
static const Col cLine   = { 1, 1, 1, 0.06f };
static const Col cText   = { 0.95f, 0.95f, 0.96f, 1 };
static const Col cDim    = { 0.60f, 0.62f, 0.66f, 1 };
static const Col cAccent = { 1.0f, 0.60f, 0.16f, 1 };
static const Col cOff    = { 0.26f, 0.27f, 0.31f, 1 };
static const Col cPill   = { 1, 1, 1, 0.07f };

static int g_sw, g_sh;
static float g_alphaMul = 1.0f;

static void SetColor(Col c, float am = 1.0f) { q_glUniform4f(u_color, c.r, c.g, c.b, c.a * am * g_alphaMul); }

static void DrawRect(float x, float y, float w, float h, float r, Col c, float am = 1.0f)
{
    if (w <= 0 || h <= 0) return;
    float v[16] = { x - 1, y - 1, 0, 0,  x + w + 1, y - 1, 0, 0,  x - 1, y + h + 1, 0, 0,  x + w + 1, y + h + 1, 0, 0 };
    q_glUniform1f(u_mode, 0);
    q_glUniform4f(u_rect, x + w * 0.5f, y + h * 0.5f, w * 0.5f, h * 0.5f);
    float mr = (w < h ? w : h) * 0.5f; if (r > mr) r = mr;
    q_glUniform1f(u_rad, r);
    SetColor(c, am);
    q_glBufferData(GL_ARRAY_BUFFER, sizeof(v), v, GL_STREAM_DRAW);
    q_glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
static void DrawRect(const Rc& r, float rad, Col c, float am = 1.0f) { DrawRect(r.x, r.y, r.w, r.h, rad, c, am); }

static float TextW(float size, const char* s)
{
    float sc = size / FONT_PX, w = 0;
    for (; *s; s++) { int c = (unsigned char)*s; if (c < 32 || c > 126) c = '?'; w += kGlyphs[c - 32].adv * sc; }
    return w;
}

static float g_tv[256 * 6 * 4];

// y = tengah vertikal teks (berdasar tinggi huruf kapital)
static void DrawText(float x, float cy, float size, Col c, const char* s, float am = 1.0f)
{
    float sc = size / FONT_PX;
    float top = cy - 0.594f * size;
    int n = 0;
    for (; *s && n < 256; s++) {
        int ch = (unsigned char)*s; if (ch < 32 || ch > 126) ch = '?';
        const FontGlyph& g = kGlyphs[ch - 32];
        if (g.w > 0 && g.h > 0) {
            float x0 = x + g.ox * sc, y0 = top + g.oy * sc, x1 = x0 + g.w * sc, y1 = y0 + g.h * sc;
            float u0 = (float)g.x / FONT_W, v0 = (float)g.y / FONT_H, u1 = (float)(g.x + g.w) / FONT_W, v1 = (float)(g.y + g.h) / FONT_H;
            float q[24] = { x0, y0, u0, v0,  x1, y0, u1, v0,  x0, y1, u0, v1,
                            x1, y0, u1, v0,  x1, y1, u1, v1,  x0, y1, u0, v1 };
            memcpy(&g_tv[n * 24], q, sizeof(q));
            n++;
        }
        x += g.adv * sc;
    }
    if (!n) return;
    q_glUniform1f(u_mode, 1);
    SetColor(c, am);
    q_glBufferData(GL_ARRAY_BUFFER, n * 24 * sizeof(float), g_tv, GL_STREAM_DRAW);
    q_glDrawArrays(GL_TRIANGLES, 0, n * 6);
}

static void DrawTextC(const Rc& r, float size, Col c, const char* s, float am = 1.0f)
{
    DrawText(r.x + (r.w - TextW(size, s)) * 0.5f, r.y + r.h * 0.5f, size, c, s, am);
}

// Teks dipotong dengan "..." bila melebihi lebar
static void DrawTextFit(float x, float cy, float maxW, float size, Col c, const char* s, float am = 1.0f)
{
    if (maxW <= 0) return;
    if (TextW(size, s) <= maxW) { DrawText(x, cy, size, c, s, am); return; }
    char buf[100]; int n = (int)strlen(s); if (n > 90) n = 90;
    while (n > 0) {
        memcpy(buf, s, n); strcpy(buf + n, "...");
        if (TextW(size, buf) <= maxW) break;
        n--;
    }
    if (n > 0) DrawText(x, cy, size, c, buf, am);
}

// Teks nilai: perkecil sedikit; kalau masih terlalu panjang, pecah jadi dua baris di spasi terdekat tengah
static void DrawValueText(const Rc& box, float u, const char* txt, Col col, float am)
{
    float ts = 21 * u, maxW = box.w - 8 * u, need = TextW(ts, txt);
    if (need <= maxW) { DrawTextC(box, ts, col, txt, am); return; }
    if (need * 0.84f <= maxW) { DrawTextC(box, ts * maxW / need, col, txt, am); return; }
    int len = (int)strlen(txt), best = -1;
    for (int i = 1; i < len - 1 && len < 120; i++)
        if (txt[i] == ' ' && (best < 0 || abs(i - len / 2) < abs(best - len / 2))) best = i;
    if (best < 0) { DrawTextC(box, ts * maxW / need, col, txt, am); return; }
    char a[128], b[128];
    memcpy(a, txt, best); a[best] = 0; snprintf(b, sizeof(b), "%s", txt + best + 1);
    float s2 = 17.5f * u, wa = TextW(s2, a), wb = TextW(s2, b), wm = wa > wb ? wa : wb;
    if (wm > maxW) s2 *= maxW / wm;
    Rc r1 = { box.x, box.y + 3 * u, box.w, box.h * 0.5f - 3 * u }, r2 = { box.x, box.y + box.h * 0.5f, box.w, box.h * 0.5f - 3 * u };
    DrawTextC(r1, s2, col, a, am);
    DrawTextC(r2, s2, col, b, am);
}

static void Line(float x0, float y0, float x1, float y1, float th, Col c, float am = 1.0f)
{
    // garis dari titik-titik bulat kecil (cukup untuk ikon)
    float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
    int n = (int)(len / (th * 0.45f)) + 1;
    for (int i = 0; i <= n; i++) {
        float t = (float)i / n;
        DrawRect(x0 + dx * t - th * 0.5f, y0 + dy * t - th * 0.5f, th, th, th * 0.5f, c, am);
    }
}

// ---------------------------------------------------------------- nilai penggeser
static bool SliderValue(const Item& it, float* v, float* mn, float* mx, float* st, const char** unit)
{
    if (it.fval) { *v = *it.fval; *mn = it.fmin; *mx = it.fmax; *st = it.fstep; *unit = it.unit; return true; }
    if (IsShaderSetting(it.id)) {
        ShaderSettingInfo inf;
        if (!Backend_ShaderInfo(it.id - C_SH, &inf)) return false;
        *v = inf.value; *mn = inf.minv; *mx = inf.maxv; *st = inf.step; *unit = inf.unit;
        return true;
    }
    return false;
}
static void FmtValue(char* buf, int n, float v, float step, const char* unit)
{
    int dec = step >= 0.999f ? 0 : step >= 0.0999f ? 1 : step >= 0.00999f ? 2 : step >= 0.000999f ? 3 : 4;
    snprintf(buf, n, "%.*f%s%s", dec, v, unit && unit[0] ? " " : "", unit ? unit : "");
}
static float SnapValue(float v, float mn, float mx, float st)
{
    if (st > 0) v = mn + roundf((v - mn) / st) * st;
    return Clampf(v, mn, mx);
}

// ---------------------------------------------------------------- baris
static void HoldStep(double now);   // (bagian Sentuhan)
static bool IsHeld(const Item& it);
static int  g_dragSliderTab = -1, g_dragSliderIdx = -1;
static float g_dragSliderVal = 0;

static void DrawRow(const Layout& L, Item& it, float y, float h, bool lastInCard, double now)
{
    float u = L.u;
    RowParts p = RowGeom(L, it, y, h);
    if (it.kind == K_HEADER) {
        DrawTextFit(p.row.x + 6 * u, y + h - 16 * u, p.row.w - 12 * u, 19 * u, cAccent, it.label, 0.9f);
        return;
    }
    bool avail = ItemAvailable(it) || it.kind == K_LABEL;
    float am = avail ? 1.0f : 0.4f;
    if (!lastInCard) DrawRect(p.row.x + 18 * u, y + h - 1, p.row.w - 36 * u, 1.2f, 0.5f, cLine);
    float fl = (float)(now - it.flash);
    if (fl < 0.35f) DrawRect(p.row.x + 4 * u, y + 3 * u, p.row.w - 8 * u, h - 6 * u, 12 * u, cAccent, (0.35f - fl) / 0.35f * 0.22f);
    float lx = p.row.x + 18 * u;
    if (it.kind == K_LABEL) { DrawTextFit(lx, y + h * 0.5f, p.row.w - 36 * u, 19 * u, cDim, it.label); return; }

    Col dark = { 0.08f, 0.06f, 0.04f, 1 };
    switch (it.kind) {
    case K_ACTION:
        DrawTextFit(lx, y + h * 0.5f, p.action.x - lx - 14 * u, 22 * u, cText, it.label, am);
        DrawRect(p.action, 22 * u, cAccent, 0.16f * am);
        DrawTextC(p.action, 20 * u, cAccent, it.btn, am);
        break;
    case K_TOGGLE: {
        DrawTextFit(lx, y + h * 0.5f, p.sw.x - lx - 14 * u, 22 * u, cText, it.label, am);
        bool on = avail && ToggleState(it.id);
        DrawRect(p.sw, 18 * u, on ? cAccent : cOff, am);
        float kx = on ? p.sw.x + p.sw.w - 18 * u : p.sw.x + 18 * u;
        DrawRect(kx - 14 * u, p.sw.y + 4 * u, 28 * u, 28 * u, 14 * u, on ? Col{ 1, 1, 1, 1 } : Col{ 0.85f, 0.86f, 0.88f, 1 }, am);
        break;
    }
    case K_CHOICE:
    case K_CHOICE_BTN: {
        if (!IsLocalItem(it.id) && !IsHeld(it)) {          // sedang ditahan: jangan ditimpa nilai game
            int sel = Backend_LiveChoice(it.id, it.sel);
            if (sel >= 0 && sel < it.nch) it.sel = sel;
        }
        if (it.sel >= it.nch) it.sel = 0;
        DrawTextFit(lx, y + h * 0.5f, p.pill.x - lx - 12 * u, 22 * u, cText, it.label, am);
        DrawRect(p.pill, 22 * u, cPill, am);
        DrawTextC(p.left, 24 * u, cDim, "<", am);
        DrawTextC(p.right, 24 * u, cDim, ">", am);
        const char* txt = it.nch > 0 ? it.ch[it.sel] : "-";
        float rgb[3];
        if (it.nch > 0 && Backend_Swatch(it.id, ItemValue(it), rgb)) {
            float s = 24 * u;
            DrawRect(p.value.x + 2 * u, p.value.y + (p.value.h - s) * 0.5f, s, s, 6 * u, { rgb[0], rgb[1], rgb[2], 1 }, am);
            Rc tv = { p.value.x + s + 6 * u, p.value.y, p.value.w - s - 6 * u, p.value.h };
            DrawValueText(tv, u, txt, cText, am);
        } else DrawValueText(p.value, u, txt, cText, am);
        if (it.kind == K_CHOICE_BTN) {
            DrawRect(p.button, 22 * u, cAccent, am);
            DrawTextC(p.button, 20 * u, dark, it.btn, am);
        }
        break;
    }
    case K_SLIDER: {
        float v, mn, mx, st; const char* unit;
        if (!SliderValue(it, &v, &mn, &mx, &st, &unit)) { v = mn = 0; mx = 1; st = 1; unit = ""; am = 0.4f; }
        if (g_dragSliderIdx >= 0 && &g_tabs[g_dragSliderTab].items[g_dragSliderIdx] == &it) v = g_dragSliderVal;
        char vb[40]; FmtValue(vb, sizeof(vb), v, st, unit);
        float vw = TextW(21 * u, vb);
        DrawTextFit(lx, y + 24 * u, p.row.w - 36 * u - vw - 16 * u, 22 * u, cText, it.label, am);
        DrawText(p.row.x + p.row.w - 18 * u - vw, y + 24 * u, 21 * u, cAccent, vb, am);
        DrawRect(p.minus, 18 * u, cPill, am); DrawTextC(p.minus, 24 * u, cText, "-", am);
        DrawRect(p.plus, 18 * u, cPill, am);  DrawTextC(p.plus, 24 * u, cText, "+", am);
        float t = mx > mn ? Clampf((v - mn) / (mx - mn), 0, 1) : 0;
        DrawRect(p.track, 3 * u, cOff, am);
        DrawRect(p.track.x, p.track.y, p.track.w * t, p.track.h, 3 * u, cAccent, am);
        float kx = p.track.x + p.track.w * t;
        DrawRect(kx - 13 * u, p.track.y + 3 * u - 13 * u, 26 * u, 26 * u, 13 * u, Col{ 1, 1, 1, 1 }, am);
        break;
    }
    }
}

static void DrawFloatingButton(const Layout& L, bool pressed)
{
    float u = L.u, r = L.btnR;
    DrawRect(L.btnX - r - 3 * u, L.btnY - r - 1 * u, 2 * r + 6 * u, 2 * r + 6 * u, r + 3 * u, { 0, 0, 0, 0.35f });
    DrawRect(L.btnX - r, L.btnY - r, 2 * r, 2 * r, r, g_open ? cAccent : Col{ 0.10f, 0.11f, 0.13f, 0.88f });
    DrawRect(L.btnX - r + 2 * u, L.btnY - r + 2 * u, 2 * r - 4 * u, 2 * r - 4 * u, r - 2 * u,
             g_open ? cAccent : Col{ 0.14f, 0.15f, 0.18f, 0.9f }, pressed ? 0.7f : 1.0f);
    Col ic = g_open ? Col{ 0.08f, 0.06f, 0.04f, 1 } : cAccent;
    for (int i = -1; i <= 1; i++)   // ikon tiga garis
        DrawRect(L.btnX - 17 * u, L.btnY + i * 11 * u - 3 * u, 34 * u, 6 * u, 3 * u, ic);
}

struct SavedGL {
    GLint prog, vao, buf, active, tex, fbo, vp[4], sc[4];
    GLint bsr, bdr, bsa, bda, ber, bea;
    GLboolean blend, depth, cull, scissor, stencil, cmask[4];
};

static void SaveGL(SavedGL& s)
{
    q_glGetIntegerv(GL_CURRENT_PROGRAM, &s.prog);
    s.vao = 0; if (g_vao) q_glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &s.vao);
    q_glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &s.buf);
    q_glGetIntegerv(GL_ACTIVE_TEXTURE, &s.active);
    q_glActiveTexture(GL_TEXTURE0);
    q_glGetIntegerv(GL_TEXTURE_BINDING_2D, &s.tex);
    q_glGetIntegerv(GL_FRAMEBUFFER_BINDING, &s.fbo);
    q_glGetIntegerv(GL_VIEWPORT, s.vp);
    q_glGetIntegerv(GL_SCISSOR_BOX, s.sc);
    q_glGetIntegerv(GL_BLEND_SRC_RGB, &s.bsr); q_glGetIntegerv(GL_BLEND_DST_RGB, &s.bdr);
    q_glGetIntegerv(GL_BLEND_SRC_ALPHA, &s.bsa); q_glGetIntegerv(GL_BLEND_DST_ALPHA, &s.bda);
    q_glGetIntegerv(GL_BLEND_EQUATION_RGB, &s.ber); q_glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &s.bea);
    s.blend = q_glIsEnabled(GL_BLEND); s.depth = q_glIsEnabled(GL_DEPTH_TEST);
    s.cull = q_glIsEnabled(GL_CULL_FACE); s.scissor = q_glIsEnabled(GL_SCISSOR_TEST);
    s.stencil = q_glIsEnabled(GL_STENCIL_TEST);
    q_glGetBooleanv(GL_COLOR_WRITEMASK, s.cmask);
}

static void En(GLenum cap, GLboolean on) { if (on) q_glEnable(cap); else q_glDisable(cap); }

static void RestoreGL(const SavedGL& s)
{
    En(GL_BLEND, s.blend); En(GL_DEPTH_TEST, s.depth); En(GL_CULL_FACE, s.cull);
    En(GL_SCISSOR_TEST, s.scissor); En(GL_STENCIL_TEST, s.stencil);
    q_glColorMask(s.cmask[0], s.cmask[1], s.cmask[2], s.cmask[3]);
    q_glBlendFuncSeparate(s.bsr, s.bdr, s.bsa, s.bda);
    q_glBlendEquationSeparate(s.ber, s.bea);
    q_glScissor(s.sc[0], s.sc[1], s.sc[2], s.sc[3]);
    q_glViewport(s.vp[0], s.vp[1], s.vp[2], s.vp[3]);
    q_glBindFramebuffer(GL_FRAMEBUFFER, s.fbo);
    q_glBindTexture(GL_TEXTURE_2D, s.tex);
    q_glActiveTexture(s.active);
    if (g_vao) q_glBindVertexArray(s.vao);
    else { q_glDisableVertexAttribArray(0); q_glDisableVertexAttribArray(1); }
    q_glBindBuffer(GL_ARRAY_BUFFER, s.buf);
    q_glUseProgram(s.prog);
}

static void ScissorRc(const Rc& r)
{
    int x0 = (int)floorf(r.x), y0 = (int)floorf(r.y), x1 = (int)ceilf(r.x + r.w), y1 = (int)ceilf(r.y + r.h);
    q_glScissor(x0, g_sh - y1, x1 - x0, y1 - y0);
}

// ---------------------------------------------------------------- bagian jendela
static void DrawTitle(const Layout& L, int pressedBtn)
{
    float u = L.u;
    float tx = L.title.x + 22 * u, cy = L.title.y + L.title.h * 0.5f;
    DrawText(tx, cy, 26 * u, cAccent, "Cheat");
    float x2 = tx + TextW(26 * u, "Cheat");
    DrawText(x2, cy, 26 * u, cText, "Menu");
    if (g_ui.collapsed) {   // jendela diciutkan: nama kategori di judul
        float x3 = x2 + TextW(26 * u, "Menu") + 14 * u;
        DrawTextFit(x3, cy, L.bMin.x - x3 - 10 * u, 20 * u, cDim, g_tabs[g_ui.tab].name);
    }
    const Rc* bs[3] = { &L.bMin, &L.bFull, &L.bClose };
    for (int k = 0; k < 3; k++) DrawRect(*bs[k], 22 * u, cPill, pressedBtn == k ? 2.2f : 1.0f);
    // ikon ciutkan / bentangkan
    float mx = L.bMin.x + L.bMin.w * 0.5f, my = L.bMin.y + L.bMin.h * 0.5f;
    if (g_ui.collapsed) { Line(mx - 9 * u, my - 4 * u, mx, my + 5 * u, 4 * u, cText); Line(mx, my + 5 * u, mx + 9 * u, my - 4 * u, 4 * u, cText); }
    else { Line(mx - 9 * u, my + 4 * u, mx, my - 5 * u, 4 * u, cText); Line(mx, my - 5 * u, mx + 9 * u, my + 4 * u, 4 * u, cText); }
    // ikon layar penuh / jendela
    float fx = L.bFull.x + L.bFull.w * 0.5f, fy = L.bFull.y + L.bFull.h * 0.5f;
    if (g_ui.fullscreen && !g_ui.collapsed) {
        float s = 7 * u;
        Line(fx - s + 3 * u, fy - s - 3 * u, fx + s + 3 * u, fy - s - 3 * u, 3 * u, cDim);
        Line(fx + s + 3 * u, fy - s - 3 * u, fx + s + 3 * u, fy + s - 3 * u, 3 * u, cDim);
        DrawRect(fx - s - 3 * u, fy - s + 3 * u, 2 * s, 2 * s, 3 * u, cText);
        DrawRect(fx - s, fy - s + 6 * u, 2 * s - 6 * u, 2 * s - 6 * u, 1 * u, Col{ 0.2f, 0.21f, 0.24f, 1 });
    } else {
        float s = 10 * u;
        DrawRect(fx - s, fy - s, 2 * s, 2 * s, 3 * u, cText);
        DrawRect(fx - s + 3 * u, fy - s + 3 * u, 2 * s - 6 * u, 2 * s - 6 * u, 1 * u, Col{ 0.2f, 0.21f, 0.24f, 1 });
    }
    // ikon tutup
    float cx = L.bClose.x + L.bClose.w * 0.5f, ccy = L.bClose.y + L.bClose.h * 0.5f;
    Line(cx - 8 * u, ccy - 8 * u, cx + 8 * u, ccy + 8 * u, 4 * u, cText);
    Line(cx - 8 * u, ccy + 8 * u, cx + 8 * u, ccy - 8 * u, 4 * u, cText);
}

static void DrawCategories(const Layout& L)
{
    float u = L.u;
    ClampSide(L);
    if (L.sideMode) DrawRect(L.side.x, L.side.y, L.side.w, L.side.h, 0, cSide);
    else DrawRect(L.side.x, L.side.y + L.side.h - 1, L.side.w, 1.2f, 0, cLine);
    q_glEnable(GL_SCISSOR_TEST);
    ScissorRc(L.side);
    for (int i = 0; i < kTabCount; i++) {
        Rc r = CatRect(L, i);
        bool sel = i == g_ui.tab;
        if (L.sideMode) {
            if (r.y + r.h < L.side.y || r.y > L.side.y + L.side.h) continue;
            if (sel) { DrawRect(r, 14 * u, cAccent, 0.16f); DrawRect(r.x, r.y + 12 * u, 4 * u, r.h - 24 * u, 2 * u, cAccent); }
            DrawTextFit(r.x + 18 * u, r.y + r.h * 0.5f, r.w - 26 * u, 21 * u, sel ? cAccent : cText, g_tabs[i].name, sel ? 1.0f : 0.8f);
        } else {
            if (r.x + r.w < L.side.x || r.x > L.side.x + L.side.w) continue;
            DrawRect(r, 21 * u, sel ? cAccent : cPill, sel ? 1.0f : 1.0f);
            DrawTextC(r, 21 * u, sel ? Col{ 0.08f, 0.06f, 0.04f, 1 } : cText, g_tabs[i].name);
        }
    }
    q_glDisable(GL_SCISSOR_TEST);
}

static void DrawList(const Layout& L, Tab& t, double now)
{
    float u = L.u;
    ClampScroll(L, t);
    q_glEnable(GL_SCISSOR_TEST);
    ScissorRc(L.content);
    Rc card = CardX(L);
    // kartu per bagian
    float y = L.content.y + 10 * u - t.scroll;
    int start = -1; float cardTop = 0;
    for (int i = 0; i <= t.count; i++) {
        bool hdr = i == t.count || t.items[i].kind == K_HEADER;
        float ih = i < t.count ? ItemH(L, t.items[i], i == 0) : 0;
        if (hdr) {
            if (start >= 0) DrawRect(card.x, cardTop, card.w, y - cardTop, 16 * u, cCard);
            start = -1;
        } else if (start < 0) { start = i; cardTop = y; }
        y += ih;
    }
    y = L.content.y + 10 * u - t.scroll;
    for (int i = 0; i < t.count; i++) {
        float ih = ItemH(L, t.items[i], i == 0);
        bool last = i + 1 >= t.count || t.items[i + 1].kind == K_HEADER;
        if (y + ih >= L.content.y && y <= L.content.y + L.content.h) DrawRow(L, t.items[i], y, ih, last, now);
        y += ih;
    }
    q_glDisable(GL_SCISSOR_TEST);
    float ch = ContentHeight(L, t);
    if (ch > L.content.h) {
        float bh = L.content.h * L.content.h / ch, by = L.content.y + (L.content.h - bh) * (t.scroll / (ch - L.content.h));
        DrawRect(L.content.x + L.content.w - 7 * u, by, 3.5f * u, bh, 2 * u, cDim, 0.5f);
    }
}

// ---------------------------------------------------------------- pemilih
static Item* PickItem()
{
    if (g_pickTab < 0 || g_pickTab >= kTabCount || g_pickIdx < 0 || g_pickIdx >= g_tabs[g_pickTab].count) return nullptr;
    Item* it = &g_tabs[g_pickTab].items[g_pickIdx];
    return (it->kind == K_CHOICE || it->kind == K_CHOICE_BTN) ? it : nullptr;
}
static Rc PickHeader(const Layout& L) { return { L.content.x, L.content.y, L.content.w, 64 * L.u }; }
static Rc PickList(const Layout& L) { return { L.content.x, L.content.y + 64 * L.u, L.content.w, L.content.h - 64 * L.u }; }
static Rc PickBack(const Layout& L) { return { L.content.x + 14 * L.u, L.content.y + 10 * L.u, 120 * L.u, 44 * L.u }; }
static float PickRowH(const Layout& L) { return 54 * L.u; }
static void ClampPick(const Layout& L, const Item& it)
{
    float mx = it.nch * PickRowH(L) + 20 * L.u - PickList(L).h; if (mx < 0) mx = 0;
    g_pickScroll = Clampf(g_pickScroll, 0, mx);
}
static void OpenPicker(const Layout& L, int tab, int idx)
{
    g_pickTab = tab; g_pickIdx = idx;
    Item* it = PickItem();
    if (!it) { g_pickTab = g_pickIdx = -1; return; }
    g_pickScroll = it->sel * PickRowH(L) - PickList(L).h * 0.5f + PickRowH(L) * 0.5f;
    ClampPick(L, *it);
}
static void ClosePicker() { g_pickTab = g_pickIdx = -1; }

static void DrawPicker(const Layout& L)
{
    Item* it = PickItem();
    if (!it) return;
    float u = L.u;
    ClampPick(L, *it);
    DrawRect(L.content, 0, Col{ cPanel.r, cPanel.g, cPanel.b, 1 });
    Rc hd = PickHeader(L), back = PickBack(L);
    DrawRect(back, 22 * u, cPill);
    DrawTextC(back, 20 * u, cText, "< Kembali");
    char title[96]; snprintf(title, sizeof(title), "%s (%d)", it->label, it->nch);
    DrawTextFit(back.x + back.w + 16 * u, hd.y + hd.h * 0.5f, hd.x + hd.w - back.x - back.w - 30 * u, 22 * u, cAccent, title);
    DrawRect(hd.x, hd.y + hd.h - 1, hd.w, 1.2f, 0, cLine);
    Rc lr = PickList(L);
    q_glEnable(GL_SCISSOR_TEST);
    ScissorRc(lr);
    float rh = PickRowH(L);
    int first = (int)(g_pickScroll / rh); if (first < 0) first = 0;
    for (int i = first; i < it->nch; i++) {
        float y = lr.y + 10 * u + i * rh - g_pickScroll;
        if (y > lr.y + lr.h) break;
        Rc r = { lr.x + 14 * u, y, lr.w - 28 * u, rh - 4 * u };
        bool sel = i == it->sel;
        if (sel) DrawRect(r, 14 * u, cAccent, 0.16f);
        float rgb[3]; float tx = r.x + 18 * u;
        int val = it->values ? it->values[i] : i;
        if (Backend_Swatch(it->id, val, rgb)) {
            DrawRect(tx, r.y + (r.h - 26 * u) * 0.5f, 26 * u, 26 * u, 6 * u, { rgb[0], rgb[1], rgb[2], 1 });
            tx += 38 * u;
        }
        DrawTextFit(tx, r.y + r.h * 0.5f, r.x + r.w - tx - 40 * u, 21 * u, sel ? cAccent : cText, it->ch[i]);
        if (sel) DrawRect(r.x + r.w - 28 * u, r.y + r.h * 0.5f - 6 * u, 12 * u, 12 * u, 6 * u, cAccent);
    }
    if (!it->nch) DrawTextC({ lr.x, lr.y, lr.w, 80 * u }, 20 * u, cDim, "(kosong)");
    q_glDisable(GL_SCISSOR_TEST);
    float ch = it->nch * rh + 20 * u;
    if (ch > lr.h) {
        float bh = lr.h * lr.h / ch; if (bh < 30 * u) bh = 30 * u;
        float by = lr.y + (lr.h - bh) * (g_pickScroll / (ch - lr.h));
        DrawRect(lr.x + lr.w - 7 * u, by, 3.5f * u, bh, 2 * u, cDim, 0.6f);
    }
}

// ---------------------------------------------------------------- render
static int g_target = 0;               // lihat bagian Sentuhan
static int g_titleBtn = -1;
enum { T_NONE, T_PANEL_LIST, T_BTN, T_MOVE, T_RESIZE, T_TBTN, T_CATS, T_PICK, T_SLIDER, T_BLOCK };

static void PrepareTab()
{
    if (g_ui.tab < 0 || g_ui.tab >= kTabCount) g_ui.tab = 0;
    SyncDynLists();
    if (g_ui.tab == TAB_CHEAT && g_cheatItems[0].sel == CC_ACTIVE) BuildCheatList(CC_ACTIVE);
    if (g_ui.tab == TAB_SHADER) BuildShaderTab(false);
}

void UI_Render(int W, int H, bool gameActive)
{
    if (W <= 0 || H <= 0) return;
    pthread_mutex_lock(&g_lock);
    g_W = W; g_H = H;
    g_active = gameActive;
    double now = Now();
    bool showToast = now - g_toastT < 2.4;
    bool draw = gameActive && (g_open || g_ui.ownButton || showToast);
    if (!draw || !UI_InitGL()) { pthread_mutex_unlock(&g_lock); return; }

    SavedGL sv; SaveGL(sv);
    g_sw = W; g_sh = H;
    q_glBindFramebuffer(GL_FRAMEBUFFER, CM_TARGET_FBO);
    q_glViewport(0, 0, W, H);
    q_glDisable(GL_DEPTH_TEST); q_glDisable(GL_CULL_FACE); q_glDisable(GL_STENCIL_TEST); q_glDisable(GL_SCISSOR_TEST);
    q_glEnable(GL_BLEND);
    q_glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
    q_glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE); // alpha layar tidak diubah
    q_glColorMask(1, 1, 1, 1);
    q_glUseProgram(g_prog);
    q_glUniform2f(u_screen, (float)W, (float)H);
    q_glUniform1i(u_tex, 0);
    q_glBindTexture(GL_TEXTURE_2D, g_tex);
    if (g_vao) q_glBindVertexArray(g_vao);
    q_glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    if (!g_vao) {
        q_glEnableVertexAttribArray(0); q_glEnableVertexAttribArray(1);
        q_glVertexAttribPointer(0, 2, GL_FLOAT, 0, 16, (const void*)0);
        q_glVertexAttribPointer(1, 2, GL_FLOAT, 0, 16, (const void*)8);
    }

    Layout L = MakeLayout(W, H);
    float u = L.u;
    if (g_open) {
        HoldStep(now);
        PrepareTab();
        Col pc = cPanel; pc.a = g_ui.opacity;
        float rad = g_ui.fullscreen && !g_ui.collapsed ? 0 : 22 * u;
        if (rad > 0) DrawRect(L.win.x - 3 * u, L.win.y + 4 * u, L.win.w + 6 * u, L.win.h + 2 * u, rad + 3 * u, { 0, 0, 0, 0.35f });
        DrawRect(L.win, rad, pc);
        DrawTitle(L, g_target == T_TBTN ? g_titleBtn : -1);
        if (!g_ui.collapsed) {
            DrawRect(L.title.x, L.title.y + L.title.h - 1, L.title.w, 1.2f, 0, cLine);
            DrawCategories(L);
            if (PickItem()) DrawPicker(L);
            else DrawList(L, g_tabs[g_ui.tab], now);
            if (!g_ui.fullscreen) {   // pegangan ubah ukuran
                float gx = L.grip.x + L.grip.w - 10 * u, gy = L.grip.y + L.grip.h - 10 * u;
                for (int k = 0; k < 3; k++)
                    Line(gx - (8 + k * 8) * u, gy, gx, gy - (8 + k * 8) * u, 2.6f * u, cDim, g_target == T_RESIZE ? 1.0f : 0.6f);
            }
        }
    }

    if (g_ui.ownButton) DrawFloatingButton(L, g_target == T_BTN);

    if (showToast && g_toast[0]) {
        float a = (float)(2.4 - (now - g_toastT)); if (a > 1) a = 1; if (a < 0) a = 0;
        float sz = 20 * u, h = 48 * u, w = TextW(sz, g_toast) + 48 * u, x, y;
        if (g_open && !g_ui.collapsed) {
            float maxw = L.content.w - 40 * u; if (w > maxw) w = maxw;
            x = L.content.x + (L.content.w - w) * 0.5f; y = L.content.y + L.content.h - h - 16 * u;
        } else if (g_open) {
            if (w > W - 40 * u) w = W - 40 * u;
            x = L.win.x + (L.win.w - w) * 0.5f; y = L.win.y + L.win.h + 10 * u;
            if (y + h > H) y = L.win.y - h - 10 * u;
        } else { if (w > W - 40 * u) w = W - 40 * u; x = (W - w) * 0.5f; y = H - h - 40 * u; }
        DrawRect(x, y, w, h, h * 0.5f, { 0.03f, 0.035f, 0.045f, 0.95f }, a);
        DrawRect(x + 14 * u, y + h * 0.5f - 5 * u, 10 * u, 10 * u, 5 * u, cAccent, a);
        DrawTextFit(x + 34 * u, y + h * 0.5f, w - 46 * u, sz, cText, g_toast, a);
    }

    RestoreGL(sv);
    pthread_mutex_unlock(&g_lock);
}

// ============================ Sentuhan ============================
enum { HP_NONE, HP_LEFT, HP_RIGHT, HP_BUTTON, HP_VALUE, HP_MINUS, HP_PLUS, HP_TRACK, HP_ACTION };

static int HitItem(const Layout& L, float x, float y, int* part)
{
    *part = HP_NONE;
    if (!L.content.in(x, y)) return -1;
    Tab& t = g_tabs[g_ui.tab];
    float u = L.u;
    float yy = L.content.y + 10 * u - t.scroll;
    for (int i = 0; i < t.count; i++) {
        Item& it = t.items[i];
        float ih = ItemH(L, it, i == 0);
        RowParts p = RowGeom(L, it, yy, ih);
        yy += ih;
        if (!p.row.in(x, y)) continue;
        if (it.kind == K_CHOICE || it.kind == K_CHOICE_BTN) {
            if (p.left.in(x, y)) *part = HP_LEFT;
            else if (p.right.in(x, y)) *part = HP_RIGHT;
            else if (p.value.in(x, y)) *part = HP_VALUE;
            else if (it.kind == K_CHOICE_BTN && p.button.in(x, y)) *part = HP_BUTTON;
        } else if (it.kind == K_SLIDER) {
            Rc band = { p.track.x - 16 * u, p.track.y - 24 * u, p.track.w + 32 * u, p.track.h + 48 * u };
            if (p.minus.in(x, y)) *part = HP_MINUS;
            else if (p.plus.in(x, y)) *part = HP_PLUS;
            else if (band.in(x, y)) *part = HP_TRACK;
        } else if (it.kind == K_ACTION || it.kind == K_TOGGLE) *part = HP_ACTION;   // seluruh baris
        return i;
    }
    return -1;
}

static void StepChoice(Item& it, int dir)
{
    if (it.nch <= 0) return;
    it.sel = ((it.sel + dir) % it.nch + it.nch) % it.nch;
    if (IsLocalItem(it.id)) OnLocalChange(it);
}

// Tahan < atau >: pilihan bergulir sendiri, makin lama makin cepat
static int    g_holdTab = -1, g_holdIdx = -1, g_holdDir = 0;
static double g_holdT0 = 0, g_holdNext = 0;
static bool   g_holdUsed = false;
static int    g_finger = -1;
static float  g_tx0, g_ty0, g_tx, g_ty;
static float  g_scroll0, g_btn0x, g_btn0y;
static Rc     g_win0;
static bool   g_dragging = false;
static double g_lastTitleTap = -10;

static bool IsHeld(const Item& it)
{
    return g_holdIdx >= 0 && g_holdTab >= 0 && g_holdIdx < g_tabs[g_holdTab].count && &g_tabs[g_holdTab].items[g_holdIdx] == &it;
}

static void HoldStep(double now)
{
    if (g_holdIdx < 0 || g_finger < 0 || g_dragging || now < g_holdNext) return;
    Tab& t = g_tabs[g_holdTab];
    if (g_holdIdx >= t.count) { g_holdIdx = -1; return; }
    StepChoice(t.items[g_holdIdx], g_holdDir);
    g_holdUsed = true;
    double el = now - g_holdT0;
    g_holdNext = now + (el < 1.5 ? 0.11 : el < 3.0 ? 0.05 : 0.02);
}

static void SaveWindow(const Layout& L)
{
    if (!g_ui.fullscreen && !g_ui.collapsed) {
        g_ui.winX = L.win.x / g_W; g_ui.winY = L.win.y / g_H; g_ui.winW = L.win.w / g_W; g_ui.winH = L.win.h / g_H;
    } else if (g_ui.collapsed) { g_ui.winX = L.win.x / g_W; g_ui.winY = L.win.y / g_H; }
}

// nilai penggeser: lokal langsung, shader lewat antrean (dirapatkan di backend)
static void SetSlider(Item& it, float v, bool final)
{
    float cur, mn, mx, st; const char* unit;
    if (!SliderValue(it, &cur, &mn, &mx, &st, &unit)) return;
    v = SnapValue(v, mn, mx, st);
    if (it.fval) {
        if (it.id == C_UI_SCALE) { *it.fval = v; if (final) { g_ui.scale = v; Backend_SaveUI(); } }
        else { *it.fval = v; if (final) Backend_SaveUI(); }
    } else if (IsShaderSetting(it.id) && (v != cur || final)) Backend_Post(it.id, FloatBits(v));
}

static void ApplyPick(Item& it, int i)
{
    if (i < 0 || i >= it.nch) return;
    it.sel = i;
    if (IsLocalItem(it.id)) OnLocalChange(it);
    else { it.flash = Now(); Backend_Post(it.id, ItemValue(it)); }
}

static void LocalAction(const Layout& L, Item& it)
{
    switch (it.id) {
    case C_UI_FULL:
        g_ui.fullscreen = !g_ui.fullscreen; g_ui.collapsed = false; Backend_SaveUI(); break;
    case C_UI_RESET:
        g_ui.winX = g_ui.winY = g_ui.winW = g_ui.winH = -1; g_ui.fullscreen = g_ui.collapsed = false;
        g_ui.scale = g_scaleEdit = 1.0f; Backend_SaveUI(); ToastLocked("Jendela dikembalikan"); break;
    }
    (void)L;
}

static void Tap(const Layout& L, float x, float y)
{
    double now = Now();
    // pemilih terbuka
    if (Item* pit = PickItem()) {
        if (PickBack(L).in(x, y)) { ClosePicker(); return; }
        Rc lr = PickList(L);
        if (lr.in(x, y)) {
            int i = (int)((y - lr.y - 10 * L.u + g_pickScroll) / PickRowH(L));
            if (i >= 0 && i < pit->nch) { ApplyPick(*pit, i); ClosePicker(); }
        }
        return;
    }
    int part, i = HitItem(L, x, y, &part);
    if (i < 0) return;
    Item& it = g_tabs[g_ui.tab].items[i];
    if (it.kind == K_LABEL || it.kind == K_HEADER) return;
    if (!ItemAvailable(it)) { ToastLocked("Tidak tersedia di versi game ini"); return; }
    switch (it.kind) {
    case K_ACTION:
        it.flash = now;
        if (IsLocalItem(it.id)) LocalAction(L, it);
        else if (it.id == C_SH_RESET) Backend_Post(C_SH_RESET, g_shGroupSel);
        else Backend_Post(it.id, 0);
        break;
    case K_TOGGLE:
        it.flash = now;
        if (it.id == C_UI_FULL) LocalAction(L, it);
        else if (IsShaderSetting(it.id)) Backend_Post(it.id, FloatBits(Backend_GetToggle(it.id) ? 0.0f : 1.0f));
        else Backend_Post(it.id, 0);
        break;
    case K_CHOICE:
    case K_CHOICE_BTN:
        if (part == HP_LEFT || part == HP_RIGHT) {
            StepChoice(it, part == HP_LEFT ? -1 : 1);
            if (it.kind == K_CHOICE && !IsLocalItem(it.id)) Backend_Post(it.id, ItemValue(it));
        } else if (part == HP_BUTTON && it.nch > 0) {
            it.flash = now;
            Backend_Post(it.id, ItemValue(it));
        } else if (part == HP_VALUE || part == HP_NONE) OpenPicker(L, g_ui.tab, i);
        break;
    case K_SLIDER: {
        float v, mn, mx, st; const char* unit;
        if (!SliderValue(it, &v, &mn, &mx, &st, &unit)) break;
        if (part == HP_MINUS) SetSlider(it, v - st, true);
        else if (part == HP_PLUS) SetSlider(it, v + st, true);
        break;
    }
    }
}

static float SliderFromX(const Layout& L, int idx, float x)
{
    Tab& t = g_tabs[g_ui.tab];
    float h; float y = L.content.y + ItemY(L, t, idx, &h) - t.scroll;
    RowParts p = RowGeom(L, t.items[idx], y, h);
    float v, mn, mx, st; const char* unit;
    if (!SliderValue(t.items[idx], &v, &mn, &mx, &st, &unit)) return 0;
    float tt = p.track.w > 0 ? Clampf((x - p.track.x) / p.track.w, 0, 1) : 0;
    return SnapValue(mn + tt * (mx - mn), mn, mx, st);
}

bool UI_Touch(int type, int finger, float x, float y)
{
    // type: 2 = turun, 3 = geser, 1 = angkat (AND_TouchEvent)
    pthread_mutex_lock(&g_lock);
    bool used = false;
    if (g_W > 0) {
        Layout L = MakeLayout(g_W, g_H);
        float u = L.u;
        if (type == 2) {
            if (g_finger < 0 && g_active) {
                float dx = x - L.btnX, dy = y - L.btnY;
                g_target = T_NONE; g_titleBtn = -1;
                if (g_ui.ownButton && dx * dx + dy * dy <= (L.btnR + 10 * u) * (L.btnR + 10 * u)) {
                    g_target = T_BTN; g_btn0x = g_ui.btnX; g_btn0y = g_ui.btnY;
                } else if (g_open && L.win.in(x, y)) {
                    g_win0 = L.win;
                    if (L.title.in(x, y)) {
                        if (L.bMin.in(x, y)) { g_target = T_TBTN; g_titleBtn = 0; }
                        else if (L.bFull.in(x, y)) { g_target = T_TBTN; g_titleBtn = 1; }
                        else if (L.bClose.in(x, y)) { g_target = T_TBTN; g_titleBtn = 2; }
                        else g_target = T_MOVE;
                    } else if (!g_ui.collapsed && !g_ui.fullscreen && L.grip.in(x, y)) g_target = T_RESIZE;
                    else if (!g_ui.collapsed && L.side.in(x, y)) { g_target = T_CATS; g_scroll0 = g_sideScroll; }
                    else if (!g_ui.collapsed && L.content.in(x, y)) {
                        if (PickItem()) { g_target = T_PICK; g_scroll0 = g_pickScroll; }
                        else {
                            g_target = T_PANEL_LIST; g_scroll0 = g_tabs[g_ui.tab].scroll;
                            int part, i = HitItem(L, x, y, &part);
                            if (i >= 0) {
                                Item& it = g_tabs[g_ui.tab].items[i];
                                if ((part == HP_LEFT || part == HP_RIGHT) && ItemAvailable(it)) {
                                    double now = Now();
                                    g_holdTab = g_ui.tab; g_holdIdx = i; g_holdDir = part == HP_LEFT ? -1 : 1;
                                    g_holdT0 = now; g_holdNext = now + 0.45;
                                } else if (part == HP_TRACK && ItemAvailable(it)) {
                                    g_target = T_SLIDER; g_dragSliderTab = g_ui.tab; g_dragSliderIdx = i;
                                    g_dragSliderVal = SliderFromX(L, i, x);
                                    SetSlider(it, g_dragSliderVal, false);
                                }
                            }
                        }
                    } else g_target = T_BLOCK;   // bagian jendela lain: tetap milik menu
                }
                if (g_target != T_NONE) { g_finger = finger; g_tx0 = g_tx = x; g_ty0 = g_ty = y; g_dragging = false; used = true; }
                if (g_target != T_PANEL_LIST) { g_holdIdx = -1; }
                g_holdUsed = false;
            }
        } else if (finger == g_finger) {
            used = true;
            g_tx = x; g_ty = y;
            float dx = x - g_tx0, dy = y - g_ty0;
            if (!g_dragging && dx * dx + dy * dy > (14 * u) * (14 * u)) g_dragging = true;
            if (g_target == T_SLIDER) {
                Item& it = g_tabs[g_dragSliderTab].items[g_dragSliderIdx];
                g_dragSliderVal = SliderFromX(L, g_dragSliderIdx, x);
                SetSlider(it, g_dragSliderVal, type == 1);
            } else if (g_dragging) {
                switch (g_target) {
                case T_BTN: {
                    g_ui.btnX = g_btn0x + dx / g_W; g_ui.btnY = g_btn0y + dy / g_H;
                    float mx = L.btnR / g_W, my = L.btnR / g_H;
                    g_ui.btnX = Clampf(g_ui.btnX, mx, 1 - mx); g_ui.btnY = Clampf(g_ui.btnY, my, 1 - my);
                    break;
                }
                case T_MOVE:
                    if (g_ui.fullscreen && !g_ui.collapsed) {   // seret dari layar penuh: kembali ke jendela
                        g_ui.fullscreen = false;
                        Layout L2 = MakeLayout(g_W, g_H);
                        g_win0 = { x - L2.win.w * 0.5f, y - 30 * u - dy, L2.win.w, L2.win.h };
                        g_ui.winW = L2.win.w / g_W; g_ui.winH = L2.win.h / g_H;
                    }
                    g_ui.winX = Clampf(g_win0.x + dx, 0, g_W - g_win0.w) / g_W;
                    g_ui.winY = Clampf(g_win0.y + dy, 0, g_H - (g_ui.collapsed ? L.title.h : g_win0.h)) / g_H;
                    break;
                case T_RESIZE: {
                    float w = Clampf(g_win0.w + dx, 380 * u < g_W ? 380 * u : g_W, g_W - g_win0.x);
                    float h = Clampf(g_win0.h + dy, 260 * u < g_H ? 260 * u : g_H, g_H - g_win0.y);
                    g_ui.winX = g_win0.x / g_W; g_ui.winY = g_win0.y / g_H; g_ui.winW = w / g_W; g_ui.winH = h / g_H;
                    break;
                }
                case T_CATS:
                    g_sideScroll = g_scroll0 - (L.sideMode ? dy : dx);
                    ClampSide(L);
                    break;
                case T_PICK:
                    if (Item* it = PickItem()) { g_pickScroll = g_scroll0 - dy; ClampPick(L, *it); }
                    break;
                case T_PANEL_LIST:
                    if (!g_holdUsed) { g_tabs[g_ui.tab].scroll = g_scroll0 - dy; ClampScroll(L, g_tabs[g_ui.tab]); g_holdIdx = -1; }
                    break;
                }
            }
            if (type == 1) {
                if (g_target == T_SLIDER) { g_dragSliderIdx = g_dragSliderTab = -1; }
                else if (g_holdUsed) {
                    Tab& t = g_tabs[g_holdTab];
                    if (g_holdIdx >= 0 && g_holdIdx < t.count) {
                        Item& it = t.items[g_holdIdx];
                        if (it.kind == K_CHOICE && !IsLocalItem(it.id)) Backend_Post(it.id, ItemValue(it));
                    }
                } else if (!g_dragging) {
                    switch (g_target) {
                    case T_BTN: g_open = !g_open; break;
                    case T_TBTN:
                        if (g_titleBtn == 0 && L.bMin.in(x, y)) { g_ui.collapsed = !g_ui.collapsed; ClosePicker(); Backend_SaveUI(); }
                        else if (g_titleBtn == 1 && L.bFull.in(x, y)) {
                            if (g_ui.collapsed) g_ui.collapsed = false; else g_ui.fullscreen = !g_ui.fullscreen;
                            Backend_SaveUI();
                        } else if (g_titleBtn == 2 && L.bClose.in(x, y)) g_open = false;
                        break;
                    case T_MOVE: {
                        double now = Now();
                        if (g_ui.collapsed) { g_ui.collapsed = false; Backend_SaveUI(); }
                        else if (now - g_lastTitleTap < 0.4) { g_ui.fullscreen = !g_ui.fullscreen; Backend_SaveUI(); now = -10; }
                        g_lastTitleTap = now;
                        break;
                    }
                    case T_CATS:
                        for (int i = 0; i < kTabCount; i++)
                            if (CatRect(L, i).in(x, y)) {
                                if (g_ui.tab != i) { g_ui.tab = i; ClosePicker(); }
                                else ClosePicker();
                                if (i == TAB_CHEAT) BuildCheatList(g_cheatItems[0].sel);
                                if (i == TAB_SHADER) BuildShaderTab(true);
                            }
                        break;
                    case T_PANEL_LIST: case T_PICK: Tap(L, x, y); break;
                    }
                } else if (g_target == T_BTN || g_target == T_MOVE || g_target == T_RESIZE) {
                    SaveWindow(MakeLayout(g_W, g_H));
                    Backend_SaveUI();
                }
                g_finger = -1; g_target = T_NONE; g_dragging = false; g_titleBtn = -1;
                g_holdIdx = -1; g_holdUsed = false;
            }
        }
    }
    pthread_mutex_unlock(&g_lock);
    return used;
}

// Tabel nama diisi saat modul dimuat
static struct MenuInit {
    MenuInit()
    {
        for (int i = 0; i < 24; i++) { snprintf(kHourBuf[i], 8, "%02d:00", i & 31); kHourNames[i] = kHourBuf[i]; }
        kWeatherList[0] = "Normal"; kWeatherIds[0] = -1;
        for (int i = 0; i < 23; i++) { kWeatherList[i + 1] = kWeatherNames[i]; kWeatherIds[i + 1] = i; }
        g_skinN = 0;
        for (int id = 0; id < 300; id++) {
            if (id == 74) continue;
            const SpecialSkin* sp = FindSpecialSkin(id);
            snprintf(g_skinBuf[g_skinN], sizeof(g_skinBuf[0]), "%d %s", id, sp ? sp->name : kSkinModels[id]);
            g_skinNames[g_skinN] = g_skinBuf[g_skinN]; g_skinVals[g_skinN] = id; g_skinN++;
        }
        Item* skin = ITEM(tabLook, C_SKIN);
        skin->ch = g_skinNames; skin->values = g_skinVals; skin->nch = g_skinN;
        for (int i = 0; i < 12; i++) { snprintf(kMinuteBuf[i], 8, ":%02d", (i * 5) & 63); kMinuteNames[i] = kMinuteBuf[i]; }
        for (int i = 0; i < kMissionCount; i++) { g_missionNames[i] = kMissions[i].name; g_missionIds[i] = kMissions[i].id; }
        for (int i = 0; i < kCutsceneCount; i++) g_cutNames[i] = kCutscenes[i].name;
        for (int i = 0; i < kAnimGroupCount; i++) g_animGroupNames[i] = kAnimGroups[i].ifp;
        for (int i = 0; i < N(g_animIdx); i++) g_animIdx[i] = i;
        BuildStatLevels(ITEM(tabPlayer, C_STATSEL)->sel);
        BuildAnimList(ITEM(tabStyle, C_ANIMGROUP)->sel);
        for (int i = 0; i < 128; i++) { snprintf(g_colBuf[i], sizeof(g_colBuf[0]), "No. %d", i & 127); g_colNames[i] = g_colBuf[i]; }
        BuildWeaponList(ITEM(tabWeapon, C_WEAPCAT)->sel);
        BuildVehicleList(ITEM(tabVehicle, C_VEHCAT)->sel);
        BuildCheatList(g_cheatItems[0].sel);
        g_tabs[TAB_SHADER].count = 0;
    }
} s_menuInit;

// dipanggil setelah g_ui dibaca dari INI
void UI_ConfigLoaded()
{
    pthread_mutex_lock(&g_lock);
    g_scaleEdit = g_ui.scale;
    if (g_ui.tab < 0 || g_ui.tab >= kTabCount) g_ui.tab = 0;
    pthread_mutex_unlock(&g_lock);
}

#ifdef CM_TEST
// ---------------------------------------------------------------- kait uji host
// titik bagian item 'id' di kategori aktif (digulir supaya terlihat).
// part: 0 aksi/saklar, 1 panah kiri, 2 panah kanan, 3 tombol pilihan, 4 kotak nilai (pemilih), 5 tengah penggeser,
//       6 tombol -, 7 tombol +
bool UI_TestItemPoint(int id, int part, float* x, float* y)
{
    Layout L = MakeLayout(g_W, g_H);
    Tab& t = g_tabs[g_ui.tab];
    for (int i = 0; i < t.count; i++) {
        if (t.items[i].id != id || t.items[i].kind == K_HEADER || t.items[i].kind == K_LABEL) continue;
        float h, top = ItemY(L, t, i, &h);
        if (top - t.scroll < 0 || top + h - t.scroll > L.content.h) { t.scroll = top - L.content.h * 0.5f; ClampScroll(L, t); }
        RowParts p = RowGeom(L, t.items[i], L.content.y + top - t.scroll, h);
        Rc r = part == 0 ? (t.items[i].kind == K_TOGGLE ? p.sw : p.action) : part == 1 ? p.left : part == 2 ? p.right :
               part == 3 ? p.button : part == 4 ? p.value : part == 5 ? p.track : part == 6 ? p.minus : p.plus;
        *x = r.x + r.w * 0.5f; *y = r.y + r.h * 0.5f;
        return true;
    }
    return false;
}
const char* UI_TestItemText(int id)
{
    Tab& t = g_tabs[g_ui.tab];
    for (int i = 0; i < t.count; i++)
        if (t.items[i].id == id && t.items[i].kind != K_HEADER && t.items[i].kind != K_LABEL)
            return t.items[i].nch > 0 ? t.items[i].ch[t.items[i].sel] : "";
    return nullptr;
}
const char* UI_TestToast() { return g_toast; }
int UI_TestItemCount(int id)
{
    Tab& t = g_tabs[g_ui.tab];
    for (int i = 0; i < t.count; i++) if (t.items[i].id == id && t.items[i].kind != K_HEADER && t.items[i].kind != K_LABEL) return t.items[i].nch;
    return -1;
}
// titik tengah kategori ke-i (daftar samping digulir supaya terlihat)
void UI_TestTabCenter(int i, float* x, float* y)
{
    Layout L = MakeLayout(g_W, g_H);
    Rc r = CatRect(L, i);
    if (L.sideMode ? (r.y < L.side.y || r.y + r.h > L.side.y + L.side.h) : (r.x < L.side.x || r.x + r.w > L.side.x + L.side.w)) {
        g_sideScroll += L.sideMode ? r.y + r.h * 0.5f - (L.side.y + L.side.h * 0.5f) : r.x + r.w * 0.5f - (L.side.x + L.side.w * 0.5f);
        ClampSide(L);
        r = CatRect(L, i);
    }
    *x = r.x + r.w * 0.5f; *y = r.y + r.h * 0.5f;
}
// jendela & tombol judul (0 ciutkan, 1 layar penuh, 2 tutup, 3 pegangan ukuran, 4 judul)
void UI_TestWindow(float r[4]) { Layout L = MakeLayout(g_W, g_H); r[0] = L.win.x; r[1] = L.win.y; r[2] = L.win.w; r[3] = L.win.h; }
void UI_TestTitlePoint(int k, float* x, float* y)
{
    Layout L = MakeLayout(g_W, g_H);
    Rc r = k == 0 ? L.bMin : k == 1 ? L.bFull : k == 2 ? L.bClose : k == 3 ? L.grip : Rc{ L.title.x + 30 * L.u, L.title.y, 120 * L.u, L.title.h };
    *x = r.x + r.w * 0.5f; *y = r.y + r.h * 0.5f;
}
// baris ke-i pemilih yang terbuka (digulir supaya terlihat); false = tidak ada pemilih
bool UI_TestPickPoint(int i, float* x, float* y)
{
    Layout L = MakeLayout(g_W, g_H);
    Item* it = PickItem();
    if (!it) return false;
    Rc lr = PickList(L);
    float rh = PickRowH(L);
    float top = 10 * L.u + i * rh;
    if (top - g_pickScroll < 0 || top + rh - g_pickScroll > lr.h) { g_pickScroll = top - lr.h * 0.5f; ClampPick(L, *it); }
    *x = lr.x + lr.w * 0.5f; *y = lr.y + top - g_pickScroll + rh * 0.5f;
    return true;
}
bool UI_TestPickerOpen() { return PickItem() != nullptr; }
int  UI_TestTab() { return g_ui.tab; }
#endif
