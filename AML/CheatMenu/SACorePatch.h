// SACorePatch.h - API publik libSACorePatch.so untuk mod lain
//
// Cara pakai di mod lain (ambil saat dibutuhkan, jangan di OnModLoad karena urutan load mod
// tidak dijamin):
//     #include "SACorePatch.h"
//     const SACorePatchAPI* sacp = SACorePatch_Get();
//     if(sacp) { const SACP_WorldState* w = sacp->GetWorld(); ... }
//
// Shader (GLSL ES 3.20) membaca WorldState yang sama lewat uniform block:
//     layout(std140, binding = 7) uniform CoreWorld { vec4 cwTime; ... };   (lihat CoreWorld.glsl)
//
// Riwayat versi API (sama dengan CoreAspects, pendahulu SA Core Patch):
// Versi 2 menambah render pass (RENDER_PASS.md) dan info modul path. Anggota struct API v1 tidak
// berubah urutan, jadi mod yang dibuat untuk v1 tetap jalan.
// Versi 3 menambah besaran cahaya siap pakai di akhir SACP_WorldState (iradiansi RGB matahari, langit,
// pantulan tanah, bulan; koefisien kabut; faktor lampu menyala). UBO CoreWorld jadi 256 byte.
// Shader yang mendeklarasikan anggota v3 WAJIB memastikan SACorePatch_Get() versi 3 tersedia
// (UBO versi lama hanya 160 byte).
#pragma once
#include <stdint.h>
#include <dlfcn.h>

#define SACP_API_VERSION 4

// Semua anggota vec4 -> layout identik dengan uniform block std140 "CoreWorld".
// Satuan fisika: lux (iluminansi), meter, radian.  Waktu = waktu di dalam game.
typedef struct SACP_WorldState
{
    float time[4];      // x jam game 0..24 (pecahan), y hari ke-n dalam tahun 1..365,
                        // z fase bulan 0..1 (0 baru, 0.5 purnama), w detik nyata sejak mulai (wrap 3600)
    float sunDir[4];    // xyz arah ke matahari (dunia GTA: +X timur, +Y utara, +Z atas), w elevasi (rad)
    float sunColor[4];  // rgb transmisi atmosfer (maks 1), w iluminansi normal langsung (lux)
    float moonDir[4];   // xyz arah ke bulan, w elevasi (rad)
    float moonColor[4]; // rgb transmisi, w iluminansi normal langsung bulan (lux)
    float sky[4];       // x iluminansi difus langit horizontal (lux), y iluminansi total horizontal (lux),
                        // z EV100 (adaptasi halus), w exposure = 1 / (1.2 * 2^EV100)
    float atmos[4];     // x tutupan awan 0..1, y kekeruhan aerosol (faktor), z koefisien kabut (1/m),
                        // w jarak pandang meteorologis (m)
    float scatter[4];   // rgb kedalaman optik zenit total (Rayleigh+Mie+ozon), w kedalaman optik Mie 550nm
    float weather[4];   // x tipe cuaca lama, y tipe baru, z interpolasi 0..1, w intensitas hujan 0..1
    float surface[4];   // x kebasahan permukaan 0..1 (model fisika, waktu game), y WetRoads game,
                        // z di interior (0/1), w di bawah air 0..1

    // ---- v3: besaran cahaya siap pakai (dihitung sekali per frame di CPU) ----
    // "pre-exposed" = nilai fisika x exposure (sky[3]). Radiansi permukaan Lambert = albedo/pi x iradiansi
    // langsung menjadi nilai layar linear sebelum tone mapping (siang terang ~0.1..1, aman untuk mediump).
    // RGB linear Rec.709; luminans(rgb) = iluminansi (lux) x exposure.
    float sunIrr[4];    // rgb iradiansi matahari pada bidang tegak lurus sinar (pre-exposed), w pre-exposure (= sky[3])
    float skyIrr[4];    // rgb iradiansi difus langit pada bidang horizontal (pre-exposed), w lampu kota menyala 0..1
    float groundIrr[4]; // rgb iradiansi pantulan tanah = albedo tanah x iradiansi global horizontal (pre-exposed),
                        // w albedo tanah
    float moonIrr[4];   // rgb iradiansi bulan pada bidang tegak lurus sinar (pre-exposed), w isi genangan 0..1 (sejak 1.6.0; dulu 0)
    float fogRay[4];    // rgb koefisien hamburan Rayleigh dekat tanah (1/m), w g fase Mie (Henyey-Greenstein)
    float fogMie[4];    // rgb koefisien ekstingsi aerosol/kabut dekat tanah (1/m), w albedo hamburan tunggal Mie
} SACP_WorldState;

typedef void (*SACP_Callback)(const SACP_WorldState* ws, void* user);
typedef int  (*SACP_LuaCFunction)(void* L);   // L = lua_State*

// ------------------------------------------------------------------ render pass (v2)
// Tahap dalam satu frame, berurutan. Callback jalan di thread render (konteks GL aktif) tepat di
// titik itu dalam aliran perintah RenderQueue game.
enum
{
    SACP_STAGE_FRAME_START = 0,  // tepat setelah swap frame sebelumnya (semua frame, termasuk menu)
    SACP_STAGE_SCENE_BEGIN,      // awal RenderScene: kamera 3D sudah di-clear, belum ada yang digambar
    SACP_STAGE_SKY_END,          // langit & awan selesai (CClouds::Render), geometri dunia belum
    SACP_STAGE_OPAQUE_END,       // dunia padat selesai (CRenderer::RenderEverythingBarRoads)
    SACP_STAGE_WATER_BEGIN,      // sebelum air (CWaterLevel::RenderWater)
    SACP_STAGE_WATER_END,        // setelah air
    SACP_STAGE_SCENE_END,        // dunia 3D selesai (akhir RenderScene)
    SACP_STAGE_POST_BEGIN,       // sebelum post-effect bawaan game (CPostEffects::MobileRender)
    SACP_STAGE_POST_END,         // setelah post-effect bawaan
    SACP_STAGE_HUD_BEGIN,        // sebelum HUD & teks 2D (Render2dStuff)
    SACP_STAGE_HUD_END,          // setelah HUD
    SACP_STAGE_FRAME_END,        // tepat sebelum swap (semua frame, termasuk menu)
    SACP_STAGE_COUNT,
    SACP_STAGE_CUSTOM = -1       // dari QueueRenderCall
};

// flag AddRenderPass / QueueRenderCall
#define SACP_PASS_KEEP_STATE 1   // jangan simpan & pulihkan state GL (pass mengurus state sendiri)

typedef struct SACP_RenderContext
{
    int          stage;            // SACP_STAGE_*
    unsigned int frame;            // nomor frame, naik tiap swap
    unsigned int contextSerial;    // naik tiap konteks GL baru: buat ulang objek GL milikmu
    const SACP_WorldState* world;    // WorldState terbaru di thread render
    unsigned int worldUBO;         // buffer uniform block CoreWorld (0 = belum ada)
    int          uboBinding;       // binding point CoreWorld (default 7)
    int          viewport[4];      // viewport game saat titik ini (x, y, w, h)
    unsigned int drawFramebuffer;  // FBO gambar game saat ini (0 = layar)
    unsigned int readFramebuffer;  // FBO baca game saat ini
} SACP_RenderContext;

typedef void (*SACP_RenderPassFn)(const SACP_RenderContext* ctx, void* user);

// Render target sederhana (tekstur + FBO). Isi semua 0 sebelum dipakai pertama kali.
typedef struct SACP_RenderTarget
{
    unsigned int texture;
    unsigned int framebuffer;
    int          width, height, format;
    unsigned int contextSerial;    // dipakai internal untuk deteksi konteks GL baru
} SACP_RenderTarget;
#define SACP_RT_RGBA8   0
#define SACP_RT_RGBA16F 1

// ================================================================ v4: pengaturan (SACorePatch.ini) dari mod lain
#define SACP_SETTING_BOOL    0
#define SACP_SETTING_INT     1
#define SACP_SETTING_FLOAT   2
#define SACP_SETTING_RESTART 1      // flags: berlaku setelah game dibuka ulang (nilai disimpan sebagai menunggu)
typedef struct SACP_Setting
{
    const char* section;            // bagian .ini, mis. "Shadows"
    const char* key;                // kunci .ini, mis. "Strength"
    const char* group;              // kelompok tampilan (bahasa Indonesia), mis. "Bayangan"
    const char* label;              // nama tampilan
    const char* unit;               // satuan ("" = tanpa satuan)
    int   type;                     // SACP_SETTING_*
    float minValue, maxValue, step; // bool: 0, 1, 1
    float defaultValue;
    int   flags;
} SACP_Setting;

typedef struct SACorePatchAPI
{
    int version;

    // WorldState frame ini (thread game). Pointer tetap valid; isinya diperbarui tiap frame.
    const SACP_WorldState* (*GetWorld)(void);

    // Dipanggil di thread game tiap frame, setelah WorldState & aspek simulasi diperbarui.
    int  (*AddFrameCallback)(SACP_Callback cb, void* user);
    // Dipanggil di thread render (konteks GL aktif) saat WorldState baru diunggah ke UBO.
    int  (*AddRenderCallback)(SACP_Callback cb, void* user);

    unsigned int (*GetWorldUBO)(void);        // nama buffer GL uniform block CoreWorld (0 = belum ada)
    int  (*GetWorldUBOBinding)(void);         // binding point (default 7)

    const char* (*GetAssetsDir)(void);        // .../com.rockstargames.gtasa/assets
    // Script Lua dihapus sejak SA Core Patch 1.1. Slot di bawah tetap ada supaya urutan struct tidak
    // bergeser: GetScriptDir mengembalikan "", RegisterLuaFunction selalu 0, helper Lua tidak berbuat apa-apa.
    const char* (*GetScriptDir)(void);
    int  (*RegisterLuaFunction)(const char* name, SACP_LuaCFunction fn);

    void (*Log)(const char* fmt, ...);

    // (dihapus, lihat di atas)
    int         (*LuaGetTop)(void* L);
    long long   (*LuaCheckInteger)(void* L, int idx);
    double      (*LuaCheckNumber)(void* L, int idx);
    const char* (*LuaCheckString)(void* L, int idx);
    void        (*LuaPushInteger)(void* L, long long v);
    void        (*LuaPushNumber)(void* L, double v);
    void        (*LuaPushString)(void* L, const char* s);
    void        (*LuaPushBoolean)(void* L, int b);
    void        (*LuaPushNil)(void* L);
    int         (*LuaError)(void* L, const char* msg);

    // ================================================================ v2: render pass
    // Daftarkan pass di satu tahap (boleh dari thread mana saja, sebaiknya saat init).
    // Hasil: id (>= 0) atau -1. Pass jalan berurutan sesuai urutan daftar.
    int  (*AddRenderPass)(int stage, SACP_RenderPassFn fn, void* user, int flags);
    void (*RemoveRenderPass)(int id);
    // Sisipkan panggilan ke thread render di titik saat ini dalam aliran perintah game.
    // Hanya dari thread game (mis. di dalam hook fungsi render game). Hasil 1 = masuk antrean.
    int  (*QueueRenderCall)(SACP_RenderPassFn fn, void* user, int flags);
    int  (*IsRenderPassActive)(void);         // 1 = marker RenderQueue terpasang

    // Helper (thread render, di dalam pass)
    void (*DrawFullscreenTriangle)(void);     // 3 verteks tanpa atribut (VAO internal)
    const char* (*GetFullscreenVS)(void);     // vertex shader 320 es pasangannya (out vec2 vUV)
    const char* (*GetCoreWorldGLSL)(void);    // deklarasi uniform block CoreWorld sesuai binding
    unsigned int (*CompileProgram)(const char* vs, const char* fs, char* log, int logSize);
    int  (*RT_Ensure)(SACP_RenderTarget* rt, int width, int height, int format);   // 1 = siap
    int  (*RT_CopyFramebuffer)(SACP_RenderTarget* rt);  // salin isi viewport FBO baca saat ini (RGBA8)
    void (*RT_Bind)(const SACP_RenderTarget* rt);       // jadikan target gambar + viewport penuh
    void (*RT_Release)(SACP_RenderTarget* rt);

    // ================================================================ v2: path
    const char* (*GetFilesDir)(void);         // .../com.rockstargames.gtasa/files (save, setting, cache game)
    int  (*IsPathRedirectActive)(void);       // 1 = isi OBB/APK dibaca dari assets/ dulu

    // ================================================================ v4: pengaturan
    // Dipanggil dari thread game (Get boleh dari thread mana saja). Nilai di luar batas dipotong.
    int   (*GetSettingCount)(void);
    const SACP_Setting* (*GetSetting)(int index);
    float (*GetSettingValue)(int index);      // nilai berlaku (atau menunggu, untuk SACP_SETTING_RESTART)
    int   (*SetSettingValue)(int index, float value);   // 1 = diterima
    int   (*SaveSettings)(void);              // tulis semua nilai ke SACorePatch.ini
    const char* (*GetVersionString)(void);    // mis. "1.24.0"
} SACorePatchAPI;

static inline const SACorePatchAPI* SACorePatch_Get(void)
{
    typedef const SACorePatchAPI* (*GetFn)(int);
    void* h = dlopen("libSACorePatch.so", RTLD_NOW | RTLD_NOLOAD);
    GetFn fn = (GetFn)(h ? dlsym(h, "SACorePatch_GetAPI") : dlsym(RTLD_DEFAULT, "SACorePatch_GetAPI"));
    return fn ? fn(SACP_API_VERSION) : (const SACorePatchAPI*)0;
}
