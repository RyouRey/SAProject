// CheatMenu - antarmuka menu overlay (digambar sendiri dengan OpenGL ES)
#pragma once

// ID tiap item menu (dipakai bersama oleh UI dan eksekutor cheat)
enum CheatId {
    // Pemain
    C_WANTED, C_MONEY, C_SKIN,
    // Senjata
    C_WEAPCAT, C_GIVEWEAP,
    // Kendaraan
    C_VEHCAT, C_SPAWN, C_COLOR1, C_COLOR2, C_REPAIR,
    // Dunia
    C_HOUR, C_FREEZE, C_WEATHER, C_SPEED, C_TRAFFIC,
    // Teleport
    C_TP_WAYPOINT, C_TP_PLACE, C_TP_SAVE, C_TP_LOAD,
    // Tab Cheat
    C_CHEATCAT, C_INFO,
    // ---- 1.3: Pemain
    C_HEALTHFULL, C_ARMOURFULL, C_REGEN, C_INVIS, C_NOTIRED, C_DRUNK, C_NOCONTROL, C_LOCKWANTED, C_SUICIDE,
    C_BODY, C_STATSEL, C_STATVAL,
    // Pakaian (skrip CLEO apparel)
    C_CLOTHPART, C_CLOTHITEM, C_CLOTHREMOVE, C_CLOTHREMALL,
    // Senjata
    C_FASTRELOAD, C_HUGEDMG, C_LONGRANGE, C_NOSPREAD, C_MOVEAIM, C_DUAL, C_REMOVEWEAP, C_REMOVEALLWEAP,
    // Kendaraan
    C_SPAWNDRIVER, C_ENTERNEAR, C_PASSENGER, C_SWITCHSEAT, C_FLIP, C_LOCKDOOR, C_ENGINE, C_LIGHTS, C_CARINVIS,
    C_NODMG, C_STAYBIKE, C_DOORS, C_CARSPEED, C_CARHEALTH, C_DIRT, C_DELVEH,
    // Tuning (skrip CLEO TransFender)
    C_MODCAT, C_MODITEM, C_MODREMOVE, C_MODCLEAR, C_PAINTJOB,
    // Misi (skrip CLEO mission selector)
    C_MISSION, C_FAILMISSION, C_FREEZETIMER, C_SAVEGAME, C_CUTSCENE, C_STOPCUT,
    // Dunia
    C_MINUTE, C_DAY, C_PEDDENS, C_KILLPEDS, C_DELPEDS, C_SYNCTIME,
    // Visual
    C_HUD, C_RADAR, C_NIGHTVIS, C_INFRARED, C_CCTV, C_HEATHAZE, C_DARKNESS, C_CREDITS,
    // Gaya
    C_WALKSTYLE, C_FIGHTSTYLE, C_ANIMGROUP, C_ANIM, C_ANIMLOOP, C_ANIMSTOP,
    // tambahan dari ARM: kunci laju, spawn pesawat di udara, isi peluru
    C_LOCKSPEED, C_SPAWNAIR, C_FILLAMMO,
    C_LAST_EXTRA,
    // 1.4: tab Shader (SA Core Patch) & tab Menu
    C_SH_GROUP, C_SH_SAVE, C_SH_RESET, C_SH_RETRY,
    C_UI_SCALE, C_UI_OPACITY, C_UI_FULL, C_UI_RESET, C_UI_TEXT,
    C_LAST_ID,
    // 100 cheat bawaan game: C_GC + indeks CCheat (lihat kCheats di gamedata.h)
    C_GC = 192,
    // pengaturan SA Core Patch: C_SH + indeks pengaturan API v4
    C_SH = C_GC + 100, C_SH_MAX = 200,
    C_COUNT = C_SH + C_SH_MAX
};
static_assert(C_LAST_ID <= C_GC, "ID item bertabrakan dengan ID cheat");
#define C_GAMECHEAT(i) (C_GC + (i))
static inline bool IsGameCheat(int id) { return id >= C_GC && id < C_GC + 100; }
static inline bool IsShaderSetting(int id) { return id >= C_SH && id < C_SH + C_SH_MAX; }
// Item yang hanya mengatur tampilan menu (tidak dikirim ke game)
static inline bool IsLocalItem(int id)
{
    return id == C_WEAPCAT || id == C_VEHCAT || id == C_CHEATCAT || id == C_INFO || id == C_STATSEL || id == C_ANIMGROUP ||
           id == C_SH_GROUP || (id >= C_UI_SCALE && id <= C_UI_TEXT);
}

// Daftar yang isinya dari game (dibangun backend di thread game, disalin UI saat versinya berubah)
enum DynListId { DL_CLOTHES, DL_MODCATS, DL_MODITEMS, DL_COUNT };
enum { DL_MAX = 256, DL_NAMELEN = 48 };
// Kembali versi daftar (naik tiap dibangun ulang). Kalau versinya beda dari 'have', isi daftar disalin ke
// names/vals/count (di bawah kunci backend, aman dipanggil dari thread gambar).
unsigned Backend_DynList(int list, unsigned have, char (*names)[DL_NAMELEN], int* vals, int* count);

// ---- Disediakan oleh backend (main.cpp / harness) ----
bool Backend_Available(int id);          // false = item redup (simbol game tidak ada)
bool Backend_GetToggle(int id);          // status saklar
int  Backend_LiveChoice(int id, int sel); // nilai pilihan terkini (mis. jam game); kembalikan sel jika tidak ada
void Backend_Post(int id, int value);    // antrekan aksi (dijalankan di thread game)
void Backend_SaveUI();                   // simpan g_ui (tombol melayang, jendela, ukuran) ke CheatMenu.ini

// Pengaturan shader SA Core Patch (API v4). Status: 0 = tidak ada, 1 = versi lama (tanpa pengaturan), 2 = siap.
int  Backend_ShaderStatus(char* msg, int n);
int  Backend_ShaderCount();
struct ShaderSettingInfo {
    const char* group; const char* label; const char* unit;
    int type;                  // 0 bool, 1 int, 2 float
    float minv, maxv, step, def, value;
    bool restart;              // berlaku setelah game dibuka ulang
};
bool Backend_ShaderInfo(int idx, ShaderSettingInfo* out);
static inline int FloatBits(float f) { int i; __builtin_memcpy(&i, &f, 4); return i; }
static inline float BitsFloat(int i) { float f; __builtin_memcpy(&f, &i, 4); return f; }
bool Backend_Swatch(int id, int value, float rgb[3]); // warna contoh untuk pilihan (mis. warna mobil); false = tidak ada

// ---- Disediakan oleh ui.cpp ----
struct UIConfig {
    bool  ownButton = true;   // gambar tombol melayang sendiri
    float btnX = 0.06f, btnY = 0.45f; // posisi tombol (0..1 layar)
    float scale = 1.0f;       // skala menu
    float opacity = 0.94f;    // keburaman panel
    // jendela (0..1 layar; w/h <= 0 = ukuran bawaan)
    float winX = -1, winY = -1, winW = -1, winH = -1;
    bool  fullscreen = false, collapsed = false;
    int   tab = 0;            // kategori terakhir
};
extern UIConfig g_ui;

bool UI_InitGL();                        // muat fungsi GL + buat resource (konteks GL harus aktif)
void UI_ResetGL();                       // konteks GL baru: buat ulang resource
void UI_Render(int W, int H, bool gameActive); // gambar overlay (menyimpan & memulihkan state GL)
bool UI_Touch(int type, int finger, float x, float y); // true = sentuhan dipakai menu
void UI_SetOpen(bool open);
void UI_ToggleOpen();
bool UI_IsOpen();
void UI_Toast(const char* fmt, ...);
void UI_ConfigLoaded();                  // setelah g_ui dibaca dari INI
