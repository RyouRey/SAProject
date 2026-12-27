// ===== HUD: pemanggil game ditiru dengan alamat balik aslinya (testRet) =====
static float fakeH = 29;
struct HudDemo { const char *time, *money, *ammo; float hp, ar, br; int stars, wanted; bool simple, two; };
static HudDemo hd; static uint8_t det[64], radarW[0x100], infoW[0x100]; static void* wtab[192]; static int origDraws, origBars, origPrints;
static uintptr_t keep[32]; static void stGet(int s, void* o) { *(uintptr_t*)o = keep[s]; }
static void stSet(int s, void* v) { if (s < 32) keep[s] = (uintptr_t)v; state(s, v); }
static void hText(uint32_t ret, float x, float y, const char* s) { std::vector<uint16_t> t; while (*s) t.push_back((uint8_t)*s++); t.push_back(0); if (!HudText(ret, x, y, t.data())) origPrints++; }
static void hCol(int r, int g, int b, int a) { det[0] = r; det[1] = g; det[2] = b; det[3] = a; }
static void icon(const char* key, const Box& r) { bool d; uint8_t* t = getTex(nullptr, getEntry(getDb("txd"), key, &d)); HudBegin(); const float k = 1 / GfxScale(); Quad(*(void**)t, r.left * k, r.top * k, r.right * k, r.bottom * k, 0, 0, 1, 1, C(kWhite)); HudEnd(); }
static void fakeInfo(uint8_t* w) {
    origDraws++;
    if (!s_i.on) return;
    Box r; memcpy(&r, w + 0x2C, 16); const float W = r.right - r.left, H = r.bottom - r.top;
    char b[32]; hCol(255, 255, 255, w[0x58]);
    hText(0x37D3C4, r.left + .55f * W, r.top + .05f * H, hd.time); hText(0x37D52C, r.left + .55f * W, r.top + .255f * H, hd.money);
    if (hd.simple) return;
    testRet = 0x37D920; Bar_Hook(0, r.top + .455f * H, (uint16_t)(.55f * W * .75f), 9, hd.hp, 0, 0, 1, 0, 0);
    if (hd.ar > 0) { testRet = 0x37DACC; Bar_Hook(0, r.top + .565f * H, (uint16_t)(.55f * W), 9, hd.ar, 0, 0, 1, 0, 0); }
    if (hd.two) { testRet = 0x37D920; Bar_Hook(0, r.top + 1.455f * H, (uint16_t)(.55f * W), 9, 60, 0, 0, 1, 0, 0); }
    if (hd.br > 0) { testRet = 0x37DC24; Bar_Hook(0, r.top + .675f * H, (uint16_t)(.55f * W), 9, hd.br, 0, 0, 1, 0, 0); }
    Box ic; memcpy(&ic, w + 0xAC, 16); icon("fist", ic);
    if (hd.ammo) hText(0x37E114, 0, r.top, hd.ammo);
    if (hd.wanted) for (int i = 0; i < 6; i++) { if (i < hd.wanted) { if (i == 2) hCol(115, 78, 12, 255); else hCol(144, 98, 16, 255); } else hCol(0, 0, 0, 127); hText(0x37E3E8, r.right - .15f * W * i, r.top + .8f * H, "]"); }
    (void)b;
}
static void fakeBar(float, float, uint16_t, uint8_t, float, int8_t, uint8_t, uint8_t, const void*, const void*) { origBars++; }
static uint8_t* btnObj(const char* tex, float cx, float cy, float r, bool held) {
    uint8_t* w = (uint8_t*)calloc(1, 0x100); bool d; uint8_t* t = getTex(nullptr, getEntry(getDb("mobile"), tex, &d));
    *(void**)(w + 0x10) = t; strcpy((char*)t + 0x20, tex); const float k = SH / 720.f; cx = SW - (1612 - cx) * k; cy *= k; r *= k;
    Box b = {cx - r, cy + r, cx + r, cy - r}; memcpy(w + 0x2C, &b, 16); w[0x58] = 255; w[0x55] = w[0x57] = held ? 0x99 : 255; w[0x56] = held ? 0xCC : 255; return w;
}
static void fakeBtn(uint8_t* w) { Box r; memcpy(&r, w + 0x2C, 16); HudBegin(); const float k = 1 / GfxScale(); Quad(**(void***)(w + 0x10), r.left * k, r.top * k, r.right * k, r.bottom * k, 0, 0, 1, 1, {w[0x55], w[0x56], w[0x57], w[0x58]}); HudEnd(); }
static void loadBg(const char* f) { fb.assign(SW * SH * 3, 0.45f); FILE* h = fopen(f, "rb"); if (!h) return; std::vector<uint8_t> p(1612 * 720 * 3); if (fread(p.data(), 1, p.size(), h) == p.size()) for (int y = 0; y < SH; y++) for (int x = 0; x < SW; x++) for (int c = 0; c < 3; c++) fb[(y * SW + x) * 3 + c] = p[((y * 720 / SH) * 1612 + x * 1612 / SW) * 3 + c] / 255.f; fclose(h); }
static void tU(const char* s, std::vector<uint16_t>& t) { t.clear(); while (*s) t.push_back((uint8_t)*s++); t.push_back(0); }
static void fakeShop(uint8_t* w) { // urutan panggilan CWidgetListShop::Draw
    static const char* nm[] = {"TEC9", "Micro SMG", "MP5", "Body Armor Heavy Duty Edition", "Pistol", "Silenced Pistol"}; static const char* pr[] = {"$300", "$500", "$2000", "$200", "$1200", "FREE"};
    const float L = LF(0x120A8), R = LF(0x120B0), y0 = LF(0x120B4), h = LF(0x120CC); const uint8_t c1[4] = {0, 0, 0, 255}, c2[4] = {0, 0, 0, 100};
    const float bg[4] = {*(float*)(w + 0x2C), (float)SH, *(float*)(w + 0x34), 0}; assert(HudShade(0x37B0A4, bg, c1, c1));
    for (int i = 0; i < 6; i++) { const float r[4] = {L + 1, y0 + h * (i + 1) - 1, R - 1, y0 + h * i + 1}; assert(HudShade(0x37A550, r, c1, c2)); if (i == 4) { testRet = 0x37A410; Rect_Hook(r, c1); } }
    const float gh = fakeH * SH / 720;
    for (int i = 0; i < 6; i++) { const float x = L + h * .95f, m = y0 + h * (i + .5f), g = gh * .1f; if (i == 5) hText(0x37B690, x, m - gh / 2, nm[i]); else { hText(0x37B5B8, x, m - gh - g, nm[i]); hText(0x37B648, x, m + g, pr[i]); } }
    hText(0x37B820, L + 10, SH * .1f - gh / 2, "Ammu-Nation");
}
static void hudTest() {
    s_state = stSet; syms["_Z16RwRenderStateGet13RwRenderStatePv"] = (void*)stGet; syms["_ZN5CFont7DetailsE"] = det;
    syms["_ZN15CTouchInterface10m_pWidgetsE"] = wtab; *(void**)(B + 0x850910) = wtab; static uint8_t fem[0x200]; syms["FrontEndMenuManager"] = fem; static uint8_t hc[64]; hc[28] = 144; hc[29] = 98; hc[30] = 16; syms["HudColour"] = hc; static uint8_t radio[0x100]; radio[0xAD] = 6; syms["AERadioTrackManager"] = radio;
    *(void**)(B + 0x842030) = B + 0x6EE5E4; *(void**)(B + 0x829290) = B + 0x37CEFC; *(void**)(B + 0x829810) = B + 0x37FD84; *(void**)(B + 0x83DED0) = B + 0x523EA8; *(void**)(B + 0x83F500) = B + 0x6EE91C; *(void**)(B + 0x8406A8) = B + 0x6CDE14; *(void**)(B + 0x828DE0) = B + 0x37AFCC; *(void**)(B + 0x828F10) = B + 0x37BE00; static uint8_t cam[0x100]; syms["TheCamera"] = cam;
    struct F { static float h(bool) { return fakeH * SH / 720.f; } static int16_t n(float, float, const uint16_t*) { return 2; } }; syms["_ZN5CFont9GetHeightEb"] = (void*)F::h; struct W { static float w(const uint16_t* t, uint8_t, uint8_t) { int n = 0; while (t[n]) n++; return n * fakeH * .62f * SH / 720; } }; syms["_ZN5CFont14GetStringWidthEPthh"] = (void*)W::w; syms["_ZN5CFont14GetNumberLinesEffPt"] = (void*)F::n; *(float*)(det + 0x2C) = SW * 0.9f;
    const char* so = getenv("GTASA"); FILE* f = so ? fopen(so, "rb") : nullptr;
    for (uint32_t a : {0x51D494u, 0x51D4C8u, 0x51D4FCu, 0x51D52Cu}) { assert(f); fseek(f, a, SEEK_SET); assert(fread(B + a, 4, 1, f) == 1); } // kode asli: PatchWord memeriksa isinya
    if (f) fclose(f);
    for (uint32_t s : {0x826D18, 0x827098, 0x827340, 0x8276B8, 0x8277E0, 0x827B58, 0x827C80, 0x827DA8, 0x827ED0, 0x828120, 0x828248, 0x828370, 0x828498, 0x8285C0, 0x8286E8, 0x828810, 0x8406E8}) *(void**)(B + s) = B + 0x373698;
    assert(HudInstall()); assert(*(uint32_t*)(B + 0x51D494) == 0xD503201F);
    o_info = fakeInfo; o_bar = fakeBar; o_blips = [](float) {}; o_button = fakeBtn; o_rect = [](const float*, const uint8_t*) {};
    const float k = SH / 720.f; wtab[161] = radarW; radarW[0x58] = infoW[0x58] = 255;
    Box ra = {16 * k, 238 * k, 252 * k, 2 * k}, in = {SW - 393 * k, 233 * k, SW - 27 * k, 5 * k}; memcpy(radarW + 0x2C, &ra, 16); memcpy(infoW + 0x2C, &in, 16);
    { // widget radar bawaan di HP: lingkaran 226 satuan. Harus utuh di layar dan tidak menimpa tombol (78,272) r50
        Box now = {17 * k, 222 * k, 243 * k, -4 * k}; memcpy(radarW + 0x2C, &now, 16); o_radarUpdate = [](uint8_t*) {}; RadarUpdate_Hook(radarW); memcpy(&now, radarW + 0x2C, 16);
        const float cx = (now.left + now.right) / 2 / k, cy = (now.top + now.bottom) / 2 / k, rr = (now.right - now.left) / 2 / k;
        printf("radar: tengah %.0f,%.0f jari-jari %.0f\n", cx, cy, rr);
        assert(cy - rr * 1.087f > 10 && cx - rr - 22 > 0 && hypotf(cx - 78, cy - 272) >= rr * 1.087f + 50 && cx + rr * 1.087f < 285);
        Box far = {700 * k, 500 * k, 900 * k, 300 * k}; memcpy(radarW + 0x2C, &far, 16); RadarUpdate_Hook(radarW); memcpy(&far, radarW + 0x2C, 16); assert(fabsf((far.left + far.right) / 2 - 800 * k) < 0.1f); // dipindah pemain: tetap di tempatnya
        memcpy(radarW + 0x2C, &now, 16);
    }
    Box wr = {1, 2, 3, 4}; memcpy(infoW + 0xAC, &wr, 16);
    struct Sc { HudDemo d; const char* out; int kind; } sc[] = {
        {{"07:09", "$00000350", nullptr, 82, 0, 0, 0, 0, false, false}, "hud1.ppm", 0},
        {{"21:46", "$00018250", "30-120", 38, 70, 0, 3, 3, false, false}, "hud2.ppm", 1},
        {{"12:30", "$12345678", "1000-250", 82, 40, 60, 3, 6, false, false}, "hud3.ppm", 2},
        {{"09:15", "-$0018750", "17-51", 100, 0, 45, 0, 0, false, true}, "hud4.ppm", 3},
        {{"09:15", "$00000000", nullptr, 100, 0, 0, 0, 0, true, false}, "hud5.ppm", 4}};
    for (auto& s : sc) {
        hd = s.d; infoW[0xD0] = hd.simple; loadBg(s.kind == 2 ? "/tmp/ui/bgcar.rgb" : "/tmp/ui/bgfoot.rgb"); raster = true;
        for (int i = 1; i < 13; i++) keep[i] = 100 + i; keep[10] = 5; keep[11] = 6;
        testRet = 0x51D544; Blips_Hook(-1); hCol(255, 255, 255, 255);
        if (s.kind == 1) { const float r[4] = {264 * k, 113 * k, 768 * k, 24 * k}; const uint8_t c[4] = {0, 0, 0, 255}; testClock += 1; assert(HudShade(0x377730, r, c, c)); assert(!HudShade(0x377734, r, c, c)); assert(HudHelpShift(0x37775C) == 24 * k && !HudHelpShift(5));
            HudBegin(); DrawText(kFontBody, "Press and hold the bottom left", 301, 55, 38, C(kWhite)); DrawText(kFontBody, "corner of the screen to lean.", 301, 88, 38, C(kWhite)); HudEnd(); } // tulisan aslinya digambar game
        if (s.kind == 1 || s.kind == 2) hText(0x47F57C, 0, 0, "Radio Los Santos");
        if (s.kind == 2) { hText(0x51DA9C, 0, 0, "Idlewood"); hText(0x51DF6C, 0, 0, "Voodoo"); }
        if (s.kind == 3) hText(0x51E9E8, 0, 0, "MISSION PASSED!~n~~w~$500~n~~w~RESPECT +");
        if (s.kind == 4) hText(0x51E9E8, 0, 0, "~r~MISSION FAILED!");
        const float sy = 604 * k;
        if (s.kind == 0) hText(0x51E6A0, SW / 2.f, sy, "~s~The ~r~courier~s~ is losing stuff, kill him before it's all lost.");
        if (s.kind == 1) hText(0x51E6A0, SW / 2.f, sy, "~s~There's a lowrider meeting in ~y~El Corona~s~. If you hurry you might make it there. ~s~Hey! Get back in the ~b~vehicle~s~!");
        if (s.kind == 2) { cam[0x43] = 1; hText(0x51E6A0, SW / 2.f, 622 * k, "~s~All we had to do, was follow the damn train, CJ! Man, that is a long line of text to see where it breaks."); cam[0x43] = 0; }
        if (s.kind == 3) { cam[0x43] = 1; testRet = 0x51F6D4; std::vector<uint16_t> t; for (const char* c = "Big Smoke"; *c; c++) t.push_back(*c); t.push_back(0); Bottom_Hook(0, 0, t.data()); cam[0x43] = 0; }
        if (s.kind == 4) { loadBg("/tmp/ui/bgfoot.rgb"); testRet = 0x51ED24; const uint16_t t[] = {'W', 'a', 's', 't', 'e', 'd', 0}; Bottom_Hook(0, 0, t); }
        testRet = 0; Info_Hook(infoW); assert(!memcmp(infoW + 0xAC, &wr, 16));
        for (int i = 1; i < 13; i++) if (i == 1 || i == 2 || i == 6 || i == 8 || i == 9 || i == 12) assert(keep[i] == 100u + i); // state game kembali
        uint8_t* bs[] = {btnObj("enterandexit2", 1515, 392, 56, false), btnObj("shoot", 1515, 508, 56, s.kind == 1), btnObj("sprint2", 1510, 632, 66, false), btnObj("hud_crouch", 1390, 520, 50, false), btnObj("hud_swim", 1390, 632, 50, false)};
        for (auto b : bs) { Button_Hook(b); free(b); }
        save(s.out);
    }
    { // toko
        static uint8_t* w = (uint8_t*)calloc(1, 0x12200);
        o_shop = fakeShop; w[0x58] = 255; Box b = {0, 700 * k, 520 * k, 130 * k}; memcpy(w + 0x2C, &b, 16);
        *(float*)(w + 0x120A8) = 20 * k; *(float*)(w + 0x120B0) = 500 * k; *(float*)(w + 0x120B4) = 130 * k; *(float*)(w + 0x120CC) = 95 * k; *(int*)(w + 0x120D8) = 1; *(int*)(w + 0x120DC) = 4;
        loadBg("/tmp/ui/bgfoot.rgb"); hCol(255, 255, 255, 255); fakeH = 32; Shop_Hook(w); assert(!s_list); fakeH = 29; save("hud6.ppm");
        assert(!HudShade(0x37A550, &b.left, det, det)); // di luar daftar: gambar asli
        free(w);
    }
    { // misi sampingan
        loadBg("/tmp/ui/bgcar.rgb"); const uint8_t c1[4] = {0, 0, 0, 255}, c2[4] = {0, 0, 0, 128}; fakeH = 22; std::vector<uint16_t> t;
        const char* lab[] = {"Time", "Fares", "Damage"}; const char* val[] = {"01:24", "12", ""};
        for (int i = 0; i < 3; i++) { const float y = (250 + i * 39) * k, r[4] = {SW - 420 * k, y + 38 * k, SW - 110 * k, y}; assert(HudShade(0x37CB08, r, c2, c1)); const float ty = y + 19 * k - 11 * k; hCol(180, 25, 29, 255); if (i) hCol(144, 98, 16, 255); hText(0x37CB84, r[0] + 9 * k, ty, lab[i]);
            if (i < 2) hText(0x37CBD4, r[2] - 9 * k, ty, val[i]); else { testRet = 0x37CC78; Bar_Hook(r[2] - 130 * k, y + 9 * k, (uint16_t)(120 * k), (uint8_t)(20 * k), 64, 0, 0, 1, 0, 0); } }
        fakeH = 60; tU("3", t); testRet = 0x51EE74; hCol(144, 98, 16, 255); Bottom_Hook(SW / 2.f, 240 * k, t.data());
        fakeH = 29; hText(0x51F180, SW / 2.f, 270 * k, "Tip ~y~$150~s~ Speed Bonus!"); hText(0x51EF80, SW / 2.f, 330 * k, "Level 3~n~Fares dropped off: 12"); hText(0x3D94FC, SW / 2.f, 430 * k, "Come back when you're not so busy."); save("hud7.ppm"); origPrints = 0;
    }
    { // status pemain, balapan, taruhan
        loadBg("/tmp/ui/bgcar.rgb"); const uint8_t c1[4] = {0, 0, 0, 255}, c2[4] = {0, 0, 0, 128}; fakeH = 24; const int was = origPrints;
        auto ori = [&](int o) { det[0x19] = o == 0; det[0x1A] = o == 2; };
        const float X = 30 * k, X2 = 470 * k, r1[4] = {X, 130 * k, X2, 80 * k}, r2[4] = {X, 370 * k, X2, 134 * k}; hCol(255, 255, 255, 255);
        assert(HudShade(0x38968C, r1, c2, c1)); ori(1); fakeH = 32; hText(0x389848, X + 8 * k, 89 * k, "Stats"); fakeH = 24; ori(2); hText(0x3898DC, X2 - 8 * k, 93 * k, "Sunday"); assert(HudShade(0x389758, r2, c2, c1)); ori(1);
        const char* st[] = {"Respect", "Stamina", "Muscle", "Fat", "Sex Appeal", "Riding Skill"}; for (int i = 0; i < 6; i++) { const float y = (140 + i * 38) * k; hText(0x389AA8, X + 8 * k, y, st[i]); testRet = 0x389B28; Bar_Hook(X + 220 * k, y + 2 * k, (uint16_t)(200 * k), (uint8_t)(20 * k), 15 + i * 15, 0, 0, 1, 0, 0); }
        const float L = 560 * k, R = 1060 * k, t0[4] = {L, 140 * k, R, 80 * k}; assert(HudShade(0x37F0D0, t0, c2, c1)); ori(0); fakeH = 36; hText(0x37F5FC, (L + R) / 2, 92 * k, "Race Results"); fakeH = 24;
        const char* nm[] = {"1st CJ", "2nd Cesar", "3rd Truth"}; const char* tm[] = {"01:24", "01:31", "$5000"}; for (int i = 0; i < 3; i++) { const float y = (142 + i * 42) * k, r[4] = {L, y + 40 * k, R, y}; assert(HudShade(0x37F310, r, c2, c1)); ori(1); hCol(255, 255, 255, 255); hText(0x37F378, L + 10 * k, y + 8 * k, nm[i]); ori(2); if (i == 2) hCol(0, 103, 0, 255); else hCol(93, 142, 190, 255); hText(0x37F490, R - 10 * k, y + 8 * k, tm[i]); }
        const char* wl[] = {"Wager", "Cash", "Win"}; const char* wv[] = {"$100", "$12500", "x6"}; for (int i = 0; i < 3; i++) { const float y = (330 + i * 42) * k, r[4] = {L, y + 40 * k, R, y}; assert(HudShade(0x38A344, r, c2, c1)); ori(1); hCol(255, 255, 255, 255); hText(0x38A5D4, L + 10 * k, y + 8 * k, wl[i]); ori(2); if (i == 2) hCol(180, 25, 29, 255); else hCol(93, 142, 190, 255); hText(0x38A69C, R - 10 * k, y + 8 * k, wv[i]); }
        assert(origPrints == was); ori(1); save("hud8.ppm");
    }
    assert(origDraws == 5 && origBars == 0 && origPrints == 0);
    hText(0x123456, 0, 0, "x"); testRet = 0x5C5758; Bar_Hook(0, 0, 1, 1, 1, 0, 0, 0, 0, 0); assert(origPrints == 1 && origBars == 1); // pemanggil lain tetap asli
    // subtitle berisi ikon tombol atau huruf di luar atlas: dikembalikan ke game
    for (const char* q : {"Tap ~m~~widget_minigame_start~ to use", "~<~~>~ Adjust", "Horn ~A~", "x~", "~r", "a\xD0z"}) { const int was = origPrints; hText(0x51E6A0, 5, 5, q); assert(origPrints == was + 1); }
    { const int was = origPrints; hText(0x51E6A0, 5, 5, ""); hText(0x51E6A0, 5, 5, "~n~~n~ "); hText(0x51E6A0, 5, 5, std::string(300, 'W').c_str()); hText(0x51E6A0, 5, 5, "~r~a~n~~g~b ~h~c~n~"); assert(origPrints == was); hText(0x51E6A0, 5, 5, std::string(500, 'i').c_str()); assert(origPrints == was + 1); origPrints = 1; }
    char m[32]; Money("$00000000", m, 32); assert(!strcmp(m, "$0")); Money("$99999999", m, 32); assert(!strcmp(m, "$99,999,999")); Money("-$1000", m, 32); assert(!strcmp(m, "-$1,000"));
    puts("HUD: LULUS");
}
