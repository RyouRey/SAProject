// HUD saat bermain: info pemain, radar, tombol sentuh, dan teks.
// Game tetap menghitung semuanya (kapan tampil, kedip, peluru, napas, posisi dan ukuran widget). Yang diganti hanya
// goresannya: teks dan batang yang digambar CWidgetPlayerInfo::Draw ditangkap di tempat panggilannya lalu digambar ulang
// dengan tata letak SAUI. Kalau panggilan itu sudah dibelokkan mod lain, alamatnya tidak cocok dan gambar asli dipakai.
#include "ui.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
using namespace ui;

#ifndef SAUI_RET
#define SAUI_RET ((uintptr_t)__builtin_return_address(0) - GameBase())
#endif

static const uint32_t kHealth = 0xC02D2D, kStar = 0xFFD35A, kBreath = 0x89A2C0, kPanel = 0x080C09;

// ---- Info pemain (kanan atas) ----
struct Box { float left, bottom, right, top; }; // urutan CRect
static void (*o_info)(uint8_t*);
static void (*o_bar)(float, float, uint16_t, uint8_t, float, int8_t, uint8_t, uint8_t, const void*, const void*);
static const uint8_t* s_details; // CFont::Details: +0 warna teks sekarang (alfanya sudah termasuk pudar)
static const uint8_t* s_colours; // HudColour
static struct { bool on, simple, armor, breath, stars; Box px; float right, top, u, h, a, xr; } s_i;

static void Info_Hook(uint8_t* w) {
    if (!w[0x58] || !GfxMeasure()) { o_info(w); return; }
    const float k = 1 / GfxScale();
    Box r;
    memcpy(&r, w + 0x2C, sizeof r);
    s_i.px = r;
    s_i.right = r.right * k; s_i.top = fminf(r.top, r.bottom) * k;
    s_i.u = fabsf(r.right - r.left) * k / 366; // 366 = lebar bawaan di layar 1612x720; ikut ukuran yang diatur pemain
    s_i.h = fabsf(r.bottom - r.top) * k;
    s_i.a = w[0x58] / 255.f;
    s_i.simple = w[0xD0] != 0;               // hanya jam dan uang, menempel di kanan
    s_i.xr = s_i.simple ? s_i.right - 4 * s_i.u : s_i.right - 133 * s_i.u;
    s_i.armor = s_i.breath = s_i.stars = false;
    // kotak senjata dipakai game untuk ikon, peluru, dan kilat geser. Daerah sentuhnya dihitung di Update, tidak ikut berubah
    Box old;
    memcpy(&old, w + 0xAC, sizeof old);
    const float u = s_i.u * GfxScale(), top = fminf(r.top, r.bottom);
    const Box icon = {r.right - 115 * u, top + 123 * u, r.right - 3 * u, top + 11 * u};
    memcpy(w + 0xAC, &icon, sizeof icon);
    s_i.on = true;
    o_info(w);
    s_i.on = false;
    memcpy(w + 0xAC, &old, sizeof old);
}

static void MeterAt(float x1, float y, float w, float h, float f, uint32_t c, float u, float a) {
    const float k = 6 * u, b = 4 * u, x0 = x1 - w;
    f = f < 0 ? 0 : f > 1 ? 1 : f;
    FillSlant(x0 - b + k, x1 + b + k, y - b, h + 2 * b, k + 2 * u, C(0, a));
    FillSlant(x0 + k, x1 + k, y, h, k, C(kWhite, a * 0.16f));
    if (f > 0.004f) FillSlant(x0 + k, x0 + k + w * f, y, h, k, C(c, a));
}
static void Meter(float x1, float y, float w, float h, float f, uint32_t c) { MeterAt(x1, y, w, h, f, c, s_i.u, s_i.a); }
static bool TimerBar(float x, float y, float w, float h, float pct);
static const uint32_t kRetHealth = 0x37D920, kRetArmor = 0x37DACC, kRetBreath = 0x37DC24;
static void Bar_Hook(float x, float y, uint16_t w, uint8_t h, float pct, int8_t e, uint8_t f, uint8_t g, const void* c, const void* c2) {
    const uintptr_t ret = SAUI_RET;
    if ((ret == 0x37CC78 || ret == 0x389B28) && TimerBar(x, y, w, h, pct)) return;
    if (!s_i.on) x += HudHelpShift(ret); // batang stat di kotak bantuan
    if (!s_i.on || (ret != kRetHealth && ret != kRetArmor && ret != kRetBreath) || !HudBegin()) { o_bar(x, y, w, h, pct, e, f, g, c, c2); return; }
    const float u = s_i.u, rw = fabsf(s_i.px.right - s_i.px.left);
    float len = rw > 0 ? w / (0.55f * rw) : 1; // panjangnya mengikuti darah maksimum
    len = 192 * u * (len > 1 ? 1 : len);
    const bool second = y > s_i.px.top + 1.2f * fabsf(s_i.px.bottom - s_i.px.top); // pemain kedua: di bawahnya
    const float x1 = s_i.xr - 4 * u, y0 = s_i.top + (second ? s_i.h : 0);
    if (ret == kRetHealth) Meter(x1, y0 + 117 * u, len, 14 * u, pct / 100, kHealth);
    else if (ret == kRetArmor) { Meter(x1, y0 + 137 * u, len, 10 * u, pct / 100, kCream); if (!second) s_i.armor = true; }
    else { Meter(x1, y0 + (s_i.armor ? 155 : 137) * u, len, 10 * u, pct / 100, kBreath); s_i.breath = true; }
    HudEnd();
}

// "$00018250" -> "$18,250"
static void Money(const char* s, char* out, size_t n) {
    char d[24];
    int k = 0;
    bool neg = false;
    for (; *s; s++) { if (*s == '-') neg = true; if (*s >= '0' && *s <= '9' && (k || *s != '0') && k < 20) d[k++] = *s; }
    if (!k) d[k++] = '0';
    size_t o = 0;
    if (neg && o + 1 < n) out[o++] = '-';
    if (o + 1 < n) out[o++] = '$';
    for (int i = 0; i < k; i++) {
        if (i && (k - i) % 3 == 0 && o + 1 < n) out[o++] = ',';
        if (o + 1 < n) out[o++] = d[i];
    }
    out[o] = 0;
}
static void Star(int i, Rgba c) { // i dihitung dari kanan
    const float u = s_i.u, y = s_i.top + (s_i.armor && s_i.breath ? 192 : 177) * u, x = s_i.xr + 4 * u - (i + 1) * 36 * u;
    DrawTextEdge(kFontOld, "]", x, y, 52.8f * u, c, c.a > 200 * s_i.a ? 2.5f * u : 0);
}
static const uint32_t kRetClock = 0x37D3C4, kRetMoney = 0x37D52C, kRetAmmo = 0x37E114, kRetStar = 0x37E3E8;
static bool InfoText(uintptr_t ret, float x, float y, const uint16_t* t) {
    if (!s_i.on || (ret != kRetClock && ret != kRetMoney && ret != kRetAmmo && ret != kRetStar) || !HudBegin()) return false;
    const float u = s_i.u;
    char s[48], m[48];
    LabelW(t, s, sizeof s, false);
    if (ret == kRetClock) DrawTextEdge(kFontPrice, s, s_i.xr, s_i.top + (11 + 26.4f) * u, 54 * u, C(kWhite, s_i.a), 3 * u, kRight);
    else if (ret == kRetMoney) { Money(s, m, sizeof m); DrawTextEdge(kFontPrice, m, s_i.xr, s_i.top + (55 + 28.3f) * u, 58 * u, C(strchr(m, '-') ? kRed : kGreen, s_i.a), 3 * u, kRight); }
    else if (ret == kRetAmmo) {
        const bool second = y > s_i.px.top + 1.2f * fabsf(s_i.px.bottom - s_i.px.top);
        const float z = FitSize(kFontPrice, s, 40 * u, 122 * u, 22 * u);
        DrawTextEdge(kFontPrice, s, s_i.right - 59 * u, s_i.top + (second ? s_i.h : 0) + (121 + 19.5f) * u, z, C(kWhite, s_i.a), 2.5f * u, kCenter);
    } else {
        // enam bintang selalu di tempatnya. Game mencetak dari kanan ke kiri: terang = aktif, hitam = belum
        const float step = 0.15f * fabsf(s_i.px.right - s_i.px.left) > 0 ? 0.15f * fabsf(s_i.px.right - s_i.px.left) : 1;
        int i = (int)((s_i.px.right - x) / step + 0.5f);
        i = i < 0 ? 0 : i > 5 ? 5 : i;
        const int lum = s_details ? s_details[0] + s_details[1] + s_details[2] : 765, full = s_colours ? s_colours[28] + s_colours[29] + s_colours[30] : 0; // warna HUD nomor 7
        if (lum < 12) Star(i, C(kWhite, 0.28f * s_i.a));
        else Star(i, C(lum * 10 < full * 9 ? 0x8A7440 : kStar, s_i.a)); // redup = bintang yang hampir hilang
    }
    HudEnd();
    return true;
}

// ---- Radar: cincin hitam menggantikan gambar radardisc ----
static void (*o_blips)(float);
static const float kRing = 0.087f; // tebal cincin terhadap jari-jari peta
// Tempat radar dihitung ulang game tiap frame (CWidget::Update), jadi perubahan di sini tidak menumpuk.
// Dikecilkan sedikit dan dijauhkan dari tepi layar: cincin dan huruf N tetap utuh, dan tidak menimpa tombol di bawahnya
// (loncat sepeda, centang misi, dst. di sekitar 78,272 jari-jari 50 pada layar 1612x720).
static const float kRadarScale = 0.92f, kRadarSide = 37, kRadarTop = 11;
static void (*o_radarUpdate)(uint8_t*);
static void RadarUpdate_Hook(uint8_t* w) {
    o_radarUpdate(w);
    if (!GfxMeasure()) return;
    float* r = (float*)(w + 0x2C); // kiri, bawah, kanan, atas
    const float g = GfxScale(), sw = GfxWidth() * g, sh = 720 * g, cx0 = (r[0] + r[2]) / 2, cy0 = (r[1] + r[3]) / 2;
    const float hx = (r[2] - r[0]) / 2 * kRadarScale, hy = (r[1] - r[3]) / 2 * kRadarScale, rad = fabsf(hx);
    if (!(rad > 1) || rad * 3 > sh) return;
    const float mx = rad * (1 + kRing) + kRadarSide * g, my = rad * (1 + kRing) + kRadarTop * g;
    const float cx = fminf(fmaxf(cx0, mx), sw - mx), cy = fminf(fmaxf(cy0, my), sh - my);
    r[0] = cx - hx; r[2] = cx + hx; r[1] = cy + hy; r[3] = cy - hy;
    if (float* h = *(float**)(w + 0x98)) { // lingkaran tahan (CHoldEffect +0x18)
        h += 6;
        for (int i = 0; i < 4; i++) h[i] = i & 1 ? cy + (h[i] - cy0) * kRadarScale : cx + (h[i] - cx0) * kRadarScale;
    }
}
static void** s_widgetTab;
static const uint8_t* s_front; // FrontEndMenuManager
static void Blips_Hook(float f) {
    if (SAUI_RET == 0x51D544) {
        void** ws = (void**)GotFunc(0x850910, s_widgetTab);
        const uint8_t* w = ws ? (const uint8_t*)ws[161] : nullptr;
        if (w && HudBegin()) {
            Box r;
            memcpy(&r, w + 0x2C, sizeof r);
            const float k = 1 / GfxScale(), rx = fabsf(r.right - r.left) * k / 2, ry = fabsf(r.bottom - r.top) * k / 2;
            const float a = s_front && s_front[0x199] == 5 ? 1 : w[0x58] / 255.f;
            FillRing((r.left + r.right) * k / 2, (r.top + r.bottom) * k / 2, rx - 1.5f, ry - 1.5f, rx * kRing + 1.5f, C(0, a));
            HudEnd();
        }
    }
    o_blips(f);
}

// ---- Tombol sentuh: latar gelap tembus pandang, hijau saat ditekan. Gambar, tempat, dan ukurannya tetap milik game ----
static void (*o_button)(uint8_t*);
static const char* const kRound[] = { // gambar berbingkai lingkaran di texdb mobile, selain yang berawalan hud_
    "accelerate", "AmmunationAccept", "BarberAccept", "basketball_shoot", "basketball_trick", "BJContinue", "BJDouble", "BJHit", "BJQuit", "BJSplit", "BJStand",
    "BlueArrow", "brake", "brassknuckle", "cam-toggle", "CarModsAccept", "ClothesAccept", "crane_down", "crane_release", "crane_up", "crouch", "drop_item",
    "enterandexit2", "fadeinbox", "FistBump", "flamethrower", "Gift", "goggles", "GreenArrow", "GymAccept", "handbrake", "horn", "hydraulicCar", "kiss",
    "leftshoot", "LetsGoHand", "menu_back", "menu_down", "menu_up", "mission_start", "No", "punch", "radiostation", "RedArrow", "shoot", "shovel", "sprint2",
    "StopHand", "StoreBuy", "TattooAccept", "YellowArrow", "Yes",
};
static bool IsRound(const char* n) {
    if (!strncasecmp(n, "hud_", 4)) {
        static const char* const kNot[] = {"analognub", "arrow", "swim", "tab", "ticks"};
        for (const char* k : kNot) if (!strcasecmp(n + 4, k)) return false;
        return true;
    }
    for (const char* k : kRound) if (!strcasecmp(n, k)) return true;
    return false;
}
static void Button_Hook(uint8_t* w) {
    const uint8_t* tex = *(uint8_t**)(w + 0x10); // CSprite2d
    if (!w[0x58] || !tex) { o_button(w); return; }
    // hasil IsRound disimpan per tekstur: nama tidak berubah selama teksturnya hidup
    static struct { const uint8_t* t; char n[32]; bool r; } memo[64];
    auto& m = memo[((uintptr_t)tex >> 4) & 63];
    if (m.t != tex || memcmp(m.n, tex + 0x20, 32)) { m.t = tex; memcpy(m.n, tex + 0x20, 32); char n[33]; memcpy(n, m.n, 32); n[32] = 0; m.r = IsRound(n); }
    if (!m.r || !HudBegin()) { o_button(w); return; }
    Box r;
    memcpy(&r, w + 0x2C, sizeof r);
    const float k = 1 / GfxScale(), rx = fabsf(r.right - r.left) * k / 2, ry = fabsf(r.bottom - r.top) * k / 2, a = w[0x58] / 255.f;
    const bool held = w[0x55] == 0x99 && w[0x56] == 0xCC && w[0x57] == 0x99; // warna yang diberikan game saat ditekan
    FillOval((r.left + r.right) * k / 2, (r.top + r.bottom) * k / 2, rx * 0.955f, ry * 0.955f, held ? C(kGreen, 0.85f * a) : C(kPanel, 0.42f * a));
    HudEnd();
    if (held) w[0x55] = w[0x56] = w[0x57] = 255;
    o_button(w);
    if (held) { w[0x55] = w[0x57] = 0x99; w[0x56] = 0xCC; }
}

// ---- Teks ----
static float s_helpBottom; // kotak bantuan yang baru digambar
static double s_helpTime = -1;
static double (*s_clock)();
static int8_t* s_radioMgr;    // AERadioTrackManager

static void DrawRadio(const char* name) {
    int idx = 0;
    if (s_radioMgr) { // urutan yang sama dengan DisplayRadioStationName
        const int sum0 = *(int*)(s_radioMgr + 0x6C) + s_radioMgr[0xAD], base = sum0 == 12 ? *(int*)(s_radioMgr + 0x6C) : 0;
        idx = base + s_radioMgr[0xAD];
        idx = idx <= 0 ? idx + 13 : idx > 13 ? idx - 13 : idx;
    }
    const Rgba c = C(kGreen);
    float top = 18;
    if (s_clock && s_helpTime >= 0 && s_clock() - s_helpTime < 0.2) top = s_helpBottom + 16; // jangan menimpa kotak bantuan
    const float cx = GfxWidth() / 2, z = FitSize(kFontPrice, name, 50, 420, 30), tw = TextWidth(kFontPrice, name, z);
    if (idx < 1 || idx > 12 || !ImgReady((Img)(kImgRadio1 + idx - 1))) { DrawTextEdge(kFontPrice, name, cx, top + 48, z, c, 3, kCenter); return; }
    const float x = cx - (96 + 18 + tw) / 2;
    DrawImg((Img)(kImgRadio1 + idx - 1), x, top, 96, 96);
    DrawTextEdge(kFontPrice, name, x + 114, top + 48, z, c, 3);
}
static void DrawBig(const uint16_t* t, float a) {
    // baris dipisah ~n~, warna ~r~ ~g~ ~w~ dst di awal baris
    struct { char s[96]; char col; } ln[5] = {};
    int n = 0;
    size_t o = 0;
    char col = 0;
    for (int i = 0; t[i] && i < 400; i++) {
        if (t[i] == '~') {
            if (!t[i + 1] || t[i + 2] != '~') continue;
            const char c = (char)t[i + 1];
            i += 2;
            if (c == 'n') { if (n >= 4) break; ln[n].s[o] = 0; if (o) n++; o = 0; }
            else if (strchr("rgbwyplos", c)) { col = c; if (!o) ln[n].col = c; }
            continue;
        }
        if (!o) ln[n].col = col;
        if (o + 1 < sizeof ln[0].s) ln[n].s[o++] = (char)t[i];
    }
    ln[n].s[o] = 0;
    if (o) n++;
    const float maxW = GfxWidth() - 460;
    float y = 232;
    for (int i = 0; i < n; i++) {
        char* s = ln[i].s;
        const bool cash = strchr(s, '$') != nullptr, digits = strpbrk(s, "0123456789") != nullptr;
        const FontId f = i && !cash && !digits ? kFontOld : kFontPrice; // hanya baris kata sesudah judul yang memakai Old English
        if (f == kFontOld) TitleCase(s);
        const float z0 = i == 0 ? 120 : cash ? 76 : 70, z = FitSize(f, s, z0, maxW, 34);
        const uint32_t c = ln[i].col == 'r' ? kRed : i == 0 ? kGreen : f == kFontOld ? kCream : kWhite;
        DrawTextEdge(f, s, GfxWidth() / 2, y + z0 * 0.488f, z, C(c, a), i ? 4 : 5, kCenter);
        y += z0 * 0.95f;
    }
}
// Subtitle: Futura bergaris tepi, dipecah per baris di sini. Teks yang berisi ikon tombol (~m~~widget..~, ~<~, dst.)
// atau huruf di luar atlas dikembalikan ke game
static float (*s_height)(bool);                       // tinggi satu baris menurut game (piksel)
static int16_t (*s_lines)(float, float, const uint16_t*);
static const uint8_t* s_camera;                       // TheCamera: +0x43 layar lebar (cutscene)
static uint32_t TokenColour(char c, uint32_t now, bool* ok) {
    switch (c | 0x20) {
        case 's': case 'w': return kText;
        case 'r': return 0xFF8A7A;
        case 'g': return kGreen;
        case 'b': return 0x9CC4FF;
        case 'y': return 0xFFD86B;
        case 'p': return 0xDDA6EC;
        case 'l': return 0xB4B9B2;
        case 'h': { // lebih terang
            uint32_t o = 0;
            for (int k = 0; k < 24; k += 8) { const uint32_t v = (now >> k & 255) * 5 / 4; o |= (v > 255 ? 255 : v) << k; }
            return o == 0xFFFFFF || now == kText ? 0xDCFFDC : o;
        }
    }
    *ok = false;
    return now;
}
struct Block { FontId f; float z, lh, maxW, edge; uint32_t col; float a; };
static bool DrawBlock(float px, float py, const uint16_t* t, const Block& bk) {
    const uint16_t* t0 = t;
    enum { Max = 400 };
    static char ch[Max + 1];
    static uint32_t col[Max + 1];
    int n = 0;
    uint32_t c = bk.col;
    bool ok = true;
    for (; *t && ok; t++) {
        if (n >= Max) return false;
        if (*t != '~') { if (*t > 0xAF || *t < 32) return false; ch[n] = (char)*t; col[n++] = c; continue; }
        if (!t[1] || t[2] != '~' || t[1] > 'z') return false;
        if ((t[1] | 0x20) == 'n') { ch[n] = '\n'; col[n++] = c; }
        else c = TokenColour((char)t[1], c, &ok);
        t += 2;
    }
    if (!ok) return false;
    ch[n] = 0;
    const float k = 1 / GfxScale(), z = bk.z, lh = bk.lh, maxW = bk.maxW;
    char ln[Max + 1];
    auto width = [&](int a, int b) { memcpy(ln, ch + a, b - a); ln[b - a] = 0; return TextWidth(bk.f, ln, z); };
    struct { int a, b; } row[8];
    int rows = 0;
    for (int i = 0; i < n && rows < 8;) {
        while (i < n && ch[i] == ' ') i++;
        int end = i, j = i; // end = batas kata terakhir yang muat
        while (j < n && ch[j] != '\n') {
            int e = j;
            while (e < n && ch[e] == ' ') e++;
            while (e < n && ch[e] != ' ' && ch[e] != '\n') e++;
            if (end > i && width(i, e) > maxW) break;
            end = j = e;
        }
        const bool brk = j < n && ch[j] == '\n';
        while (end > i && ch[end - 1] == ' ') end--;
        if (end > i) { row[rows].a = i; row[rows++].b = end; }
        i = brk ? j + 1 : j > i ? j : n;
    }
    if (!rows) return true;
    float fit = 1; // satu kata yang lebih lebar dari batas: hurufnya mengecil
    for (int r = 0; r < rows; r++) fit = fminf(fit, maxW / fmaxf(1, width(row[r].a, row[r].b)));
    // tengah balok teks sama dengan tengah balok yang akan digambar game
    const float gh = s_height ? s_height(false) * k : lh, gn = s_lines ? s_lines(px, py, t0) : rows;
    float y = py * k + gh * gn / 2 - lh * rows / 2;
    y = fminf(y, 712 - lh * rows);
    for (int r = 0; r < rows; r++, y += lh) {
        const int a = row[r].a, b = row[r].b;
        const float zz = z * fit, w = width(a, b) * fit, x = px * k - w / 2, cy = y + lh / 2;
        static const float d[8][2] = {{1, 0}, {0.707f, 0.707f}, {0, 1}, {-0.707f, 0.707f}, {-1, 0}, {-0.707f, -0.707f}, {0, -1}, {0.707f, -0.707f}};
        for (auto& o : d) DrawText(bk.f, ln, x + o[0] * bk.edge, cy + o[1] * bk.edge, zz, C(0, bk.a));
        for (int i = a; i < b;) {
            int e = i;
            while (e < b && col[e] == col[i]) e++;
            const float whole = width(a, e), part = width(i, e);
            DrawText(bk.f, ln, x + (whole - part) * fit, cy, zz, C(col[i], bk.a));
            i = e;
        }
    }
    return true;
}

static float LineH() { return s_height ? s_height(false) / GfxScale() : 29; } // satuan desain
static float CentreW(float own) { const float g = s_details ? *(const float*)(s_details + 0x2C) / GfxScale() : own; return fmaxf(420, fminf(own, g > 50 ? g : own)); }
static bool DrawSubtitle(float px, float py, const uint16_t* t) {
    const bool wide = s_camera && s_camera[0x43];
    return DrawBlock(px, py, t, {kFontBody, 42, 46, CentreW(GfxWidth() - (wide ? 300 : 620)), 2.5f, kText, 1});
}
// Pesan misi sampingan, hitungan mundur, bengkel: Pricedown, ukurannya mengikuti ukuran huruf game
static bool DrawMessage(float px, float py, const uint16_t* t, uint32_t col) {
    const float z = fminf(130, fmaxf(46, LineH() * 1.5f));
    return DrawBlock(px, py, t, {kFontPrice, z, z * 0.92f, CentreW(GfxWidth() - 460), z > 80 ? 5.f : 3.f, col, s_details ? s_details[3] / 255.f : 1});
}

// Teks yang dicetak dari garis bawahnya: Wasted/Busted dan judul misi
static void (*o_bottom)(float, float, const uint16_t*);
static void Bottom_Hook(float x, float y, const uint16_t* t) {
    const uintptr_t ret = SAUI_RET;
    const bool dead = ret == 0x51ED24, title = ret == 0x51F6D4;
    if (ret == 0x51EE74 && t && HudBegin()) { // pesan besar (hitungan mundur, dst.)
        const float n = s_lines ? s_lines(x, y, t) : 1;
        const bool done = DrawMessage(x, y - (s_height ? s_height(false) : 0) * n, t, kStar);
        HudEnd();
        if (done) return;
    }
    if (!(dead || title) || !t || !HudBegin()) { o_bottom(x, y, t); return; }
    const float a = s_details ? s_details[3] / 255.f : 1, right = GfxWidth() - 448;
    char s[96];
    LabelW(t, s, sizeof s, false);
    if (dead) DrawTextEdge(kFontOld, s, GfxWidth() / 2, 330, FitSize(kFontOld, s, 170, GfxWidth() - 460, 80), C(kWhite, a), 6, kCenter);
    else {
        const bool wide = s_camera && s_camera[0x43]; // cutscene: tidak ada tombol, jadi menempel di kanan
        DrawTextEdge(kFontPrice, s, wide ? GfxWidth() - 60 : right, wide ? 580 : 548, FitSize(kFontPrice, s, 88, right - 300, 44), C(kStar, a), 4, kRight);
    }
    HudEnd();
}

// ---- Pengatur waktu misi dan amukan: baris gelap miring, nama di kiri, angka di kanan ----
static struct { float x0, x1, y0, y1, a; } s_row;
static void Row(const float* r, const uint8_t* c) {
    const float k = 1 / GfxScale();
    s_row = {fminf(r[0], r[2]) * k, fmaxf(r[0], r[2]) * k, fminf(r[1], r[3]) * k, fmaxf(r[1], r[3]) * k, c[3] / 255.f};
    const float h = s_row.y1 - s_row.y0 - 2, sl = fminf(10, h * 0.18f);
    FillSlant(s_row.x0 + sl, s_row.x1 + sl, s_row.y0, h, sl, C(kPanel, 0.62f * s_row.a));
    FillSlant(s_row.x0 + sl, s_row.x0 + sl + 6, s_row.y0, h, sl, C(kGreen, s_row.a));
}
static uint32_t Lighter(const uint8_t* c) { // warna HUD game, diterangkan supaya terbaca di latar gelap
    if (!c || c[0] + c[1] + c[2] > 600) return kText;
    uint32_t o = 0;
    for (int i = 0; i < 3; i++) o = o << 8 | (uint32_t)(c[i] + (255 - c[i]) * 0.45f);
    return o;
}
static bool RowText(float x, float y, const uint16_t* t, bool value) {
    char s[64];
    LabelW(t, s, sizeof s, false);
    const float k = 1 / GfxScale(), h = LineH(), w = s_row.x1 - s_row.x0, rh = s_row.y1 - s_row.y0, cy = y * k + h / 2;
    if (value) DrawTextEdge(kFontPrice, s, s_row.x1 - 8, cy, FitSize(kFontPrice, s, rh * 1.15f, w * 0.44f, 12), C(kGreen, s_row.a), 2, kRight);
    else DrawText(kFontBody, s, s_row.x0 + 16, cy, FitSize(kFontBody, s, rh * 0.92f, w * 0.5f, 12), C(Lighter(s_details), s_row.a));
    return true;
}
// Kotak info, status pemain, balapan, pacuan kuda, biliar, dan taruhan: polanya sama (baris gelap, nama, nilai).
// Letak dan arahnya dari game, lebarnya tidak melebihi tulisan asli supaya kolomnya tidak bertabrakan
static float (*s_strWidth)(const uint16_t*, uint8_t, uint8_t);
template <size_t N> static bool Among(uintptr_t v, const uint32_t (&t)[N]) { for (uint32_t x : t) if (x == v) return true; return false; }
static const uint32_t kTabShade[] = {0x37FA58, 0x37EB34, 0x38A094, 0x38A344, 0x38A4CC, 0x378F84, 0x38968C, 0x389758, 0x37F0D0, 0x37F310, 0x3786B4};
static const uint32_t kTabLabel[] = {0x379114, 0x37FBFC, 0x37EBBC, 0x37F378, 0x3787F8, 0x38A5D4, 0x389AA8};
static const uint32_t kTabValue[] = {0x37926C, 0x37FC60, 0x37EC28, 0x37EC94, 0x37F490, 0x378AB8, 0x38A69C, 0x3898DC, 0x3876AC};
static const uint32_t kTabTitle[] = {0x37F5FC, 0x38A7CC, 0x389848};
static bool TableText(uintptr_t ret, float x, float y, const uint16_t* t) {
    const bool label = Among(ret, kTabLabel), value = Among(ret, kTabValue), title = Among(ret, kTabTitle);
    if (!(label || value || title) || !g_cfg.hudText || !s_details || !s_strWidth || !HudBegin()) return false;
    char s[96];
    LabelW(t, s, sizeof s, false);
    const uint8_t* c = s_details;
    const bool good = (c[0] == 93 && c[1] == 142 && c[2] == 190) || (c[0] == 0 && c[1] == 103 && c[2] == 0); // biru dan hijau nilai
    const Align al = c[0x19] ? kCenter : c[0x1A] ? kRight : kLeft;
    const float k = 1 / GfxScale(), h = LineH(), gw = s_strWidth(t, 1, 0) * k, cy = y * k + h / 2, a = c[3] / 255.f;
    float px = x * k;
    if (al == kLeft && y * k >= s_row.y0 - 2 && y * k <= s_row.y1 && px < s_row.x0 + 18 && px > s_row.x0 - 2) px = s_row.x0 + 18; // jangan menimpa garis hijau
    const FontId f = title ? kFontOld : value ? kFontPrice : kFontBody;
    const float z = FitSize(f, s, h * (title ? 1.6f : value ? 1.7f : 1.5f), fmaxf(24, gw * 1.08f), 10);
    DrawTextEdge(f, s, px, cy, z, C(title ? kWhite : good ? kGreen : Lighter(c), a), title ? 3 : value ? 2 : 0, al);
    HudEnd();
    return true;
}
static bool TimerBar(float x, float y, float w, float h, float pct) {
    if (!g_cfg.hudText || !HudBegin()) return false;
    const float k = 1 / GfxScale();
    MeterAt((x + w) * k - 4, y * k + 1, w * k - 4, h * k - 2, pct / 100, kGreen, 0.8f, s_row.a);
    HudEnd();
    return true;
}

// ---- Daftar toko dan daftar teks: panel dan baris bergaya menu. Tata letak dan sentuhannya tetap milik game ----
static void (*o_shop)(uint8_t*);
static void (*o_list)(uint8_t*);
static uint8_t* s_list; // widget daftar yang sedang digambar
static bool s_isShop;
static float LF(uint32_t off) { return *(float*)(s_list + off); }
static int LI(uint32_t off) { return *(int*)(s_list + off); }
static void Shop_Hook(uint8_t* w) { s_list = w; s_isShop = true; o_shop(w); s_list = nullptr; }
static void List_Hook(uint8_t* w) { s_list = w; s_isShop = false; o_list(w); s_list = nullptr; }
static int ListRow(float yPx) { const float h = LF(0x120CC); return h > 1 ? (int)floorf((yPx - LF(0x120B4)) / h) : -1; }
static float RowFade(float y0, float y1) { // baris yang baru masuk atau hampir keluar memudar, seperti aslinya
    const float h = LF(0x120CC), top = *(float*)(s_list + 0x38), bot = *(float*)(s_list + 0x30);
    const float out = y0 < top ? top - y0 : y1 > bot ? y1 - bot : 0;
    return h > 1 ? fmaxf(0, 1 - out / h) : 1;
}
static bool ListShade(uintptr_t ret, const float* r) {
    const float k = 1 / GfxScale(), a = s_list[0x58] / 255.f;
    const float x0 = fminf(r[0], r[2]) * k, x1 = fmaxf(r[0], r[2]) * k, y0 = fminf(r[1], r[3]), y1 = fmaxf(r[1], r[3]);
    if (ret == 0x37B0A4) { // latar toko setinggi layar, tepi kanan miring
        const Pt p[4] = {{x0, 0}, {x1 + 40, 0}, {x1 + 4, 720}, {x0, 720}}, e[4] = {{x1 + 40, 0}, {x1 + 48, 0}, {x1 + 12, 720}, {x1 + 4, 720}};
        FillPoly(p, 4, C(kInk, 0.86f * a));
        FillPoly(e, 4, C(kGreen, a));
        return true;
    }
    if (ret != 0x37A550) return false;
    const int i = ListRow((y0 + y1) / 2);
    const float f = a * RowFade(y0, y1), h = (y1 - y0) * k;
    if (i == LI(0x120D8)) {
        FillSlant(x0 + 10, x1, y0 * k, h, 10, C(0x2F4532, 0.95f * f));
        FillSlant(x0 + 10, x0 + 18, y0 * k, h, 10, C(kGreen, f));
    } else if (!s_isShop || (i & 1)) FillSlant(x0 + 10, x1, y0 * k, h, 10, s_isShop ? C(kWhite, 0.05f * f) : C(kPanel, 0.6f * f));
    return true;
}
static bool ListText(uintptr_t ret, float x, float y, const uint16_t* t) {
    const bool name = ret == 0x37B5B8, only = ret == 0x37B690, price = ret == 0x37B648, title = ret == 0x37B820, num = ret == 0x37C0D4, text = ret == 0x37C0F8;
    if (!s_list || !(name || only || price || title || num || text) || !HudBegin()) return false;
    char s[128], m[48];
    LabelW(t, s, sizeof s, false);
    const float k = 1 / GfxScale(), h = LineH(), cy = y * k + h / 2, rh = LF(0x120CC) * k, a = s_details ? s_details[3] / 255.f : 1;
    const float maxW = fmaxf(40, (LF(0x120B0) - x) * k - 12);
    const bool on = !title && ListRow(y + h / k / 2) == LI(0x120D8);
    if (title) DrawTextEdge(kFontOld, s, x * k, cy, FitSize(kFontOld, s, fminf(76, h * 1.5f), maxW, 30), C(kWhite, a), 3);
    else if (price) {
        bool plain = strchr(s, '$') != nullptr;
        for (const char* c = s; *c; c++) if (!strchr("$0123456789 -", *c)) plain = false;
        if (plain) Money(s, m, sizeof m); else snprintf(m, sizeof m, "%.47s", s);
        DrawText(kFontPrice, m, x * k, cy, FitSize(kFontPrice, m, rh * 0.42f, maxW, 14), C(plain ? kGreen : kCream, a));
    } else if (name || only) DrawText(kFontPrice, s, x * k, cy, FitSize(kFontPrice, s, rh * 0.44f, maxW, 14), C(on ? kGreen : kText, a));
    else if (num) DrawText(kFontPrice, s, x * k + 14, cy, FitSize(kFontPrice, s, h * 1.5f, 60, 14), C(kGreen, a));
    else DrawText(kFontBody, s, x * k + 14, cy, FitSize(kFontBody, s, h * 1.4f, maxW, 14), C(on ? kGreen : kText, a));
    HudEnd();
    return true;
}

static bool WorldText(uintptr_t ret, float x, float y, const uint16_t* t) {
    const bool zone = ret == 0x51DA9C, car = ret == 0x51DF6C, radio = ret == 0x47F57C, big = ret == 0x51E9E8;
    if (g_cfg.hudText && ret == 0x51E6A0) { if (!HudBegin()) return false; const bool done = DrawSubtitle(x, y, t); HudEnd(); return done; }
    const bool odd = ret == 0x51EF80 || ret == 0x51F084 || ret == 0x51F180 || ret == 0x51F420 || ret == 0x3D94FC;
    if (g_cfg.hudText && odd) { if (!HudBegin()) return false; const bool done = DrawMessage(x, y, t, ret == 0x51F180 || ret == 0x51F420 ? kStar : kText); HudEnd(); return done; }
    const bool label = ret == 0x37CB84 || ret == 0x3C8DA0 || ret == 0x3C8E98, value = ret == 0x37CBD4 || ret == 0x3C8E50 || ret == 0x3C8EF4;
    if (g_cfg.hudText && (label || value)) { if (!HudBegin()) return false; RowText(x, y, t, value); HudEnd(); return true; }
    if (!g_cfg.hudText || !(zone || car || radio || big) || !HudBegin()) return false;
    const float a = s_details ? s_details[3] / 255.f : 1, right = GfxWidth() - 448;
    char s[96];
    if (big) DrawBig(t, a);
    else {
        LabelW(t, s, sizeof s, false);
        if (zone) DrawTextEdge(kFontOld, s, right + 4, 548 + 35, FitSize(kFontOld, s, 72, right - 330, 40), C(kWhite, a), 3, kRight);
        else if (car) DrawTextEdge(kFontPrice, s, right, 496 + 27, FitSize(kFontPrice, s, 56, right - 330, 34), C(kGreen, a), 3, kRight);
        else DrawRadio(s);
    }
    HudEnd();
    return true;
}
bool HudText(uintptr_t ret, float x, float y, const uint16_t* t) { return t && (InfoText(ret, x, y, t) || ListText(ret, x, y, t) || TableText(ret, x, y, t) || WorldText(ret, x, y, t)); }

// Kotak bantuan: latar miring bergaris hijau. Tulisannya tetap ditata game (ikon tombol, warna, batang stat), hanya
// digeser ke kanan supaya garis hijaunya tidak menempel ke radar. Dua gaya: biasa (gradasi) dan atas (saat ada menu toko)
static const float kHelpShift = 24;
static void (*o_rect)(const float*, const uint8_t*);
static bool Panel(const float* r, const uint8_t* c, bool help) {
    if (!g_cfg.hudText || !HudBegin()) return false;
    const float k = 1 / GfxScale(), dx = help ? kHelpShift - 2 : 7, x0 = fminf(r[0], r[2]) * k + dx, x1 = fmaxf(r[0], r[2]) * k + dx + (help ? 8 : 0);
    const float y0 = fminf(r[1], r[3]) * k, y1 = fmaxf(r[1], r[3]) * k, a = c[3] / 255.f;
    if (a > 0 && y1 > y0) {
        FillSlant(x0, x1, y0, y1 - y0, 14, C(kPanel, 0.7f * a));
        FillSlant(x0, x0 + 9, y0, y1 - y0, 14, C(kGreen, a));
        if (help) { s_helpBottom = y1; s_helpTime = s_clock ? s_clock() : -1; }
    }
    HudEnd();
    return true;
}
static void Rect_Hook(const float* r, const uint8_t* c) {
    const uintptr_t ret = SAUI_RET;
    if (s_list && ret == 0x37A130 && s_isShop) return; // latar kedua di dalam daftar toko
    if (s_list && ret == 0x37A410 && HudBegin()) { // baris yang sedang disentuh
        const float k = 1 / GfxScale();
        FillSlant(r[0] * k + 10, r[2] * k, fminf(r[1], r[3]) * k, fabsf(r[1] - r[3]) * k, 10, C(kActHeld, 0.8f * s_list[0x58] / 255.f * RowFade(fminf(r[1], r[3]), fmaxf(r[1], r[3]))));
        HudEnd();
        return;
    }
    if (ret != 0x377C78 || !Panel(r, c, true)) o_rect(r, c);
}
bool HudShade(uintptr_t ret, const float* r, const void* c0, const void* c2) {
    if (s_list) { if (!HudBegin()) return false; const bool done = ListShade(ret, r); HudEnd(); return done; }
    if (ret == 0x37CB08 || ret == 0x3C8C28 || ret == 0x3C8CBC || Among(ret, kTabShade)) {
        if (!g_cfg.hudText || !HudBegin()) return false;
        Row(r, ((const uint8_t*)c0)[3] > ((const uint8_t*)c2)[3] ? (const uint8_t*)c0 : (const uint8_t*)c2);
        HudEnd();
        return true;
    }
    if (ret != 0x377730 && ret != 0x387950) return false; // kotak bantuan biasa, pemberitahuan simpan
    const uint8_t *a = (const uint8_t*)c0, *b = (const uint8_t*)c2;
    return Panel(r, a[3] > b[3] ? a : b, ret == 0x377730);
}
float HudHelpShift(uintptr_t ret) {
    if (!g_cfg.hudText || !(ret == 0x37775C || ret == 0x377CE8 || ret == 0x3778A8 || ret == 0x377AC8 || ret == 0x377AA8)) return 0;
    return kHelpShift * GfxScale();
}
float* HudWrap() { return s_details ? (float*)(s_details + 0x28) : nullptr; }

bool HudInstall() {
    s_details = (const uint8_t*)GameSym("_ZN5CFont7DetailsE");
    s_colours = (const uint8_t*)GameSym("HudColour");
    s_widgetTab = (void**)GameSym("_ZN15CTouchInterface10m_pWidgetsE");
    s_front = (const uint8_t*)GameSym("FrontEndMenuManager");
    *(void**)&s_clock = GameSym("_Z15OS_TimeAccuratev");
    s_radioMgr = (int8_t*)GameSym("AERadioTrackManager");
    const bool bar = (g_cfg.hud || g_cfg.hudText) && HookSlot("HUD batang", 0x842030, 0x6EE5E4, (void*)Bar_Hook, (void**)&o_bar);
    if (g_cfg.hud) {
        if (bar && HookSlot("HUD info pemain", 0x829290, 0x37CEFC, (void*)Info_Hook, (void**)&o_info)) Log("HUD: info pemain terpasang");
    }
    if (g_cfg.hudRadar && s_widgetTab && HookSlot("HUD radar", 0x83DED0, 0x523EA8, (void*)Blips_Hook, (void**)&o_blips)) {
        static const uint32_t kDisc[4][2] = {{0x51D494, 0x97F4402B}, {0x51D4C8, 0x97F4401E}, {0x51D4FC, 0x97F44011}, {0x51D52C, 0x97F44005}};
        for (auto& d : kDisc) PatchWord("HUD cincin radar asli", d[0], d[1], 0xD503201F);
        HookSlot("HUD posisi radar", 0x829810, 0x37FD84, (void*)RadarUpdate_Hook, (void**)&o_radarUpdate);
        Log("HUD: cincin radar terpasang");
    }
    if (g_cfg.hudButtons) {
        static const uint32_t kSlots[] = {0x826D18, 0x827098, 0x827340, 0x8276B8, 0x8277E0, 0x827B58, 0x827C80, 0x827DA8, 0x827ED0, 0x828120, 0x828248, 0x828370, 0x828498, 0x8285C0, 0x8286E8, 0x828810, 0x8406E8};
        int n = 0;
        for (uint32_t s : kSlots) n += HookSlot("HUD tombol", s, 0x373698, (void*)Button_Hook, (void**)&o_button);
        Log("HUD: %d jenis tombol terpasang", n);
    }
    *(void**)&s_height = GameSym("_ZN5CFont9GetHeightEb");
    *(void**)&s_lines = GameSym("_ZN5CFont14GetNumberLinesEffPt");
    *(void**)&s_strWidth = GameSym("_ZN5CFont14GetStringWidthEPthh");
    s_camera = (const uint8_t*)GameSym("TheCamera");
    if (g_cfg.hudText) HookSlot("HUD Wasted dan judul misi", 0x8406A8, 0x6CDE14, (void*)Bottom_Hook, (void**)&o_bottom);
    if (g_cfg.hudShop) {
        HookSlot("HUD daftar toko", 0x828DE0, 0x37AFCC, (void*)Shop_Hook, (void**)&o_shop);
        HookSlot("HUD daftar teks", 0x828F10, 0x37BE00, (void*)List_Hook, (void**)&o_list);
    }
    if (g_cfg.hudText || g_cfg.hudShop) HookSlot("HUD kotak bantuan", 0x83F500, 0x6EE91C, (void*)Rect_Hook, (void**)&o_rect);
    return true;
}
