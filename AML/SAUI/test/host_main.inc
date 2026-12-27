static void selFrame(uint8_t* parent, uint8_t* s, const char* out = nullptr) {
    depth = 0; push(parent); push(s);
    frameAt((uint32_t)(*(uintptr_t*)s - (uintptr_t)B) + 16, s, out);
}
int g_savedSlot = -1;
static void modsTest(uint8_t* set);
static void sauTest();
static void hudTest();
// titik ketuk sebuah urutan (tab bar atas, tombol aksi, atau daftar kiri); -1 = Resume/kembali
static double testClock = 1; static double testNow() { return testClock; }
static void P2P(const SLayout& l, int pos, int* px, int* py) {
    if (pos >= l.side.first && pos < l.side.first + l.side.count) { D2P(180, l.side.top + (pos - l.side.first + 0.4f) * l.side.step, px, py); return; }
    Bar b; PanelBar(l, l.side.current, b);
    for (int i = 0; i < b.n; i++) if (b.it[i].id == pos || (l.hub && HubIsOption(pos) && b.it[i].id == kBarOptions)) { D2P(b.it[i].x + b.it[i].w / 2, 40, px, py); return; }
    assert(!"urutan tidak ada di layar");
}
int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    B = (uint8_t*)calloc(1, 0xD40000);
    if (argc > 2) { SW = atoi(argv[1]); SH = atoi(argv[2]); }
    rs[2] = SW; rs[3] = SH;
    syms = {{"_Z16RwRenderStateSet13RwRenderStatePv", (void*)state}, {"_Z28RwIm2DRenderPrimitive_BUGFIX15RwPrimitiveTypeP14RwOpenGLVertexi", (void*)prim},
        {"_ZN22TextureDatabaseRuntime11GetDatabaseEPKc", (void*)getDb}, {"_ZN22TextureDatabaseRuntime8GetEntryEPKcRb", (void*)getEntry}, {"_ZN22TextureDatabaseRuntime12GetRWTextureEi", (void*)getTex}, {"_Z16RwTextureDestroyP9RwTexture", (void*)texDestroy},
        {"_ZN10MobileMenu15PrepareToRenderEv", (void*)prepare}, {"RsGlobal", rs},
        {"_ZN5CText3GetEPKc", (void*)textGet}, {"TheText", theText}, {"gMobileMenu", gm}, {"lastDevice", &lastDev},
        {"_ZN12CAudioEngine24ReportFrontendAudioEventEiff", (void*)sound}, {"AudioEngine", audio},
        {"_Z9UpPressedv", (void*)up}, {"_Z11DownPressedv", (void*)down},
        {"_ZN14MobileSettings8settingsE", settings}, {"_ZN20CAERadioTrackManager19GetRadioStationNameEa", (void*)stationName}, {"AERadioTrackManager", audio}};
    syms["_Z15OS_TimeAccuratev"] = (void*)testNow;
    static bool playing; static int resumes, keyst;
    struct G { static bool isPlaying(bool) { return playing; } static void onResume() { resumes++; } static int key(int) { return keyst; } };
    syms["_Z18Menu_IsPlayingGameb"] = (void*)G::isPlaying; syms["_ZN14MainMenuScreen8OnResumeEv"] = (void*)G::onResume; syms["_Z17LIB_KeyboardState13OSKeyboardKey"] = (void*)G::key;
    *(void**)(B + 0x825AC0) = B + 0x35872C;
    *(void**)(B + 0x846FE8) = B + 0x355DFC; for (uint32_t s : {0x83E6A8u, 0x825B30u, 0x825BA0u, 0x8264A0u}) *(void**)(B + s) = B + 0x359B0C;
    // vtable layar pengaturan seperti di game asli
    const uint32_t geo[] = {0x35B8E8, 0x35B8F4, 0, 0x35B954, 0x35B95C, 0x35B968, 0x35B9C8, 0x35B9D4, 0x35B9E8};
    for (uint32_t vt : kScreenVt) {
        *(void**)(B + vt + 16) = B + (vt == 0x826158 ? 0x363B48 : 0x35B510);
        for (int i = 0; i < 9; i++) if (geo[i]) *(void**)(B + vt + 8 * (12 + i)) = B + geo[i];
    }
    assert(MenuInstall());
    assert(SettingsInstall());
    *(void**)(B + 0x825FA0) = B + 0x361C3C; *(void**)(B + 0x846C40) = B + 0x35A76C; *(void**)(B + 0x844008) = B + 0x6CBEF0; *(void**)(B + 0x8453A8) = B + 0x39155C; ModsInstall();
    s_render = origR; s_update = origU; // ganti tujuan asli dengan tiruan
    s_mainUpdate = [](uint8_t* s, float dt) { (*(void (**)(uint8_t*, float))(B + 0x83E6A8))(s, dt); }; // MainMenuScreen::Update asli memanggil FlowScreen::Update
    o_update = o_updateAudio = selUpdate;
    o_left = [](uint8_t*) { return 245.f; }; o_right = [](uint8_t*) { return 630.f; }; o_scroll = [](uint8_t*) { return 0.f; };
    o_startY = [](uint8_t*) { return 100.f; }; o_endY = [](uint8_t*) { return 400.f; }; o_ySize = [](uint8_t*, int) { return 30.f; };
    o_scissor = [](uint8_t*) { return Rect4{0, 0, 0, 0}; }; o_scrolling = [](uint8_t*) { return false; };
    for (uint32_t vt : {0x825AB0u, 0x825B20u, 0x825B90u, 0x826490u}) *(void**)(B + vt + 9 * 8) = (void*)onBack;
    for (uint32_t vt : kScreenVt) *(void**)(B + vt + 9 * 8) = (void*)onBack;
    for (uint32_t vt : {kSelAction, kSelSetting, kSelRadio}) { *(void**)(B + vt + 40) = (void*)rowTitle; *(void**)(B + vt + 48) = (void*)rowInput; }
    T("FEP_RES", "Resume"); T("FEP_STG", "Start Game"); T("FEP_OPT", "Options"); T("FEP_QUI", "Quit Game"); T("FEH_STA", "Stats"); T("FEH_BRI", "Brief");
    T("FEC_RED", "Redefine Controls"); T("FEH_LOA", "Game"); T("FEO_DIS", "Display"); T("FEO_AUD", "Audio"); T("FEO_LAN", "Language Setup"); T("FEH_DIS", "Display"); T("FEH_AUD", "Audio"); T("FEH_LAN", "Language"); T("FEH_MAP", "Map"); T("FET_LG", "Load Game"); T("FES_NGA", "New Game"); T("FET_SG", "Save Game"); T("FEM_NO", "No");
    T("FEM_OFF", "Off"); T("FEM_ON", "On"); T("FED_LOW", "Low"); T("FED_MED", "Medium"); T("FED_HIG", "High"); T("FED_VHI", "Very High");
    gm[0x8E] = 1; setState(1);

    // ===== FlowScreen (v0.1) dengan status jari yang benar =====
    uint8_t* title = screenObj(0x825AB0, {"FEP_RES", "FEP_STG", "FEP_OPT", "FEP_QUI"});
    for (int i = 0; i < 6; i++) frame(title);
    assert(origRender == 0 && lastTouchFlag == 0 && gm[0x8E] == 1);
    frame(title, "t_main.ppm");
    printf("segitiga per frame: %ld\n", tris / 7);
    float cy = s_layout.top + s_layout.step * 2.5f; int px = (int)(200 * GfxScale()), py = (int)(cy * GfxScale());
    *(int*)(gm + 0xC0) = 12345; touch(px, py, 2); frame(title); assert(*(int*)(gm + 0xC0) == 0);
    setState(3); frame(title, "t_press.ppm"); assert(acted[2] == 0); // ditahan: belum dijalankan
    setState(0); int u0 = origUpdate; frame(title);
    assert(acted[2] == 1 && Selected(title) == 2 && origUpdate == u0); setState(1); frame(title);
    // geser keluar sebelum lepas = batal
    touch(px, py, 2); frame(title); touch(px, py + (int)(200 * GfxScale()), 3); frame(title); setState(0); frame(title); assert(acted[2] == 1); setState(1);
    uint8_t* pause = screenObj(0x825AB0, {"FEP_RES", "FEP_OPT", "FEH_STA", "FEH_BRI", "FEP_STG", "FEP_QUI"}); pause[0x15] = 1;
    for (int i = 0; i < 6; i++) frame(pause); downP = true; frame(pause); downP = false; frame(pause, "t_pause.ppm"); assert(Selected(pause) == 1);
    uint8_t* set = screenObj(0x825B90, {"FEC_RED", "FEH_LOA", "FEO_DIS", "FEO_AUD", "FEO_LAN"});
    for (int i = 0; i < 6; i++) frame(set);
    frame(set, "t_settings.ppm");
    { // layar Options: ketuk kategori di kolom kiri
        SLayout l = Arrange(nullptr, set, 0); int a0 = acted[2];
        P2P(l, 2, &px, &py); touch(px, py, 2); frame(set); setState(3); frame(set, "t_settings_held.ppm");
        setState(0); frame(set); assert(acted[2] == a0 + 1 && Selected(set) == 2); setState(1);
        // area kosong di panel: tidak menjalankan apa pun
        int sum = acted[0] + acted[1] + acted[2] + acted[3] + acted[4];
        D2P(l.rowX + 300, 400, &px, &py); touch(px, py, 2); frame(set); setState(0); frame(set); setState(1);
        assert(sum == acted[0] + acted[1] + acted[2] + acted[3] + acted[4]);
    }
    D2P(50, 46, &px, &py); touch(px, py, 2); frame(set); setState(0); frame(set); assert(backs == 1); setState(1);
    // ketukan di area kosong: waktu tekan dibiarkan (fitur peta game tetap jalan); mode peta = game yang menggambar
    *(int*)(gm + 0xC0) = 777; touch((int)(700 * GfxScale()), (int)(700 * GfxScale()), 2); frame(pause); assert(*(int*)(gm + 0xC0) == 777); setState(1); frame(pause);
    gm[0x8D] = 1; { int r1 = origRender; frame(pause); assert(origRender == r1 + 1 && s_drawn == nullptr); } gm[0x8D] = 0; frame(pause); assert(s_drawn == pause);
    uint8_t* other = screenObj(0x825D70, {"X"}); int r0 = origRender; frame(other); assert(origRender == r0 + 1);

    // ===== Isi pengaturan: Display =====
    settings[3] = {nullptr, kQual, 2, 0, 0, 3, 0, 0};    // daftar
    settings[4] = {nullptr, kOnOff, 1, 0, 0, 1, 0, 0};   // nyala/mati
    settings[5] = {nullptr, nullptr, 60, 0, 0, 100, 0, 1}; // slider
    settings[6] = {nullptr, kOnOff, 0, 0, 0, 1, 0, 0};
    settings[14] = {nullptr, nullptr, 3, 0, 0, 12, 0, 0}; // radio
    static int retuned; syms["_ZN12CAudioEngine11RetuneRadioEa"] = (void*)+[](void*, signed char s) { retuned = s; }; *(void**)&s_retune = syms["_ZN12CAudioEngine11RetuneRadioEa"];
    uint8_t* disp = selScreen(0x8260A0, {rowObj(kSelSetting, "Visual Quality", 3), rowObj(kSelSetting, "Shadows", 4), rowObj(kSelSetting, "Brightness", 5),
        rowObj(kSelSetting, "Frame Limiter", 6), rowObj(kSelRadio, "Radio Station", 14), rowObj(kSelAction, "Adjust HUD Layout", 0)});
    Selected(set) = 2;
    for (int i = 0; i < 8; i++) selFrame(set, disp);
    assert(s_drawn == disp && origRender == r0 + 1);
    selFrame(set, disp, "t_display.ppm");
    // ketuk baris daftar (tengah): nilai maju 2 -> 3
    rowCenter(disp, 0, 0.3f, &px, &py); touch(px, py, 2); selFrame(set, disp); assert(*(int*)(disp + 0x40) == 0);
    setState(3); selFrame(set, disp); setState(0); selFrame(set, disp); assert(settings[3].value == 3); setState(1); selFrame(set, disp);
    // panah kiri: mundur 3 -> 2 (game tidak ikut memajukan)
    { SLayout l = ArrangeFor(disp); D2P(l.valX0 + 13, l.rowTop + l.rowH * 0.5f, &px, &py); }
    touch(px, py, 2); selFrame(set, disp); setState(0); selFrame(set, disp); assert(settings[3].value == 2); setState(1); selFrame(set, disp);
    // nyala/mati
    rowCenter(disp, 1, 0.9f, &px, &py); touch(px, py, 2); selFrame(set, disp); setState(0); selFrame(set, disp); assert(settings[4].value == 0); setState(1);
    // slider: tekan di jalur lalu geser ke 3/4
    { SLayout l = ArrangeFor(disp); const float t0 = l.valX0, t1 = l.valX1 - 92, y = l.rowTop + l.rowH * 2.5f;
      D2P(t0 + (t1 - t0) * 0.5f, y, &px, &py); touch(px, py, 2); selFrame(set, disp); assert(disp[0x40] == 2 && Row(disp, 2)[0x20] == 1);
      D2P(t0 + (t1 - t0) * 0.75f, y, &px, &py); touch(px, py, 3); selFrame(set, disp, "t_slider.ppm"); assert(abs(settings[5].value - 75) <= 1);
      setState(0); selFrame(set, disp); assert(Row(disp, 2)[0x20] == 0); setState(1); }
    // radio: ketuk logo ke-6 (Radio Los Santos) dan ke-7 (baris kedua); logo ke-12 hanya ada bila Mixtape terpasang
    { SLayout l = ArrangeFor(disp); assert(l.bigRow == 4); const float c = RadioCell(l);
      auto tapR = [&](int n) { D2P(l.valX1 - 6 * c + ((n - 1) % 6 + 0.5f) * c, RowY(l, 4) + 7 + ((n - 1) / 6 + 0.5f) * c, &px, &py); touch(px, py, 2); selFrame(set, disp); setState(3); selFrame(set, disp); setState(0); selFrame(set, disp); setState(1); selFrame(set, disp); };
      for (int n = 1; n <= 11; n++) { tapR(n); assert(settings[14].value == n && retuned == 0); }
      tapR(12); assert(settings[14].value == 11);
      auto* old = s_stationName; s_stationName = [](void*, signed char v) { return v == 12 ? (const uint16_t*)u"Mixtape" : stationName(nullptr, v); };
      tapR(12); assert(settings[14].value == 12 && retuned == 12); tapR(6); assert(settings[14].value == 6); s_stationName = old; }
    rowCenter(disp, 5, 0.5f, &px, &py); touch(px, py, 2); selFrame(set, disp); setState(0); selFrame(set, disp); assert(actionRuns == 1); setState(1);
    selFrame(set, disp, "t_display2.ppm");
    // tombol kembali
    int b0 = backs; D2P(50, 46, &px, &py); touch(px, py, 2); selFrame(set, disp); setState(0); selFrame(set, disp); assert(backs == b0 + 1); setState(1);
    // pindah kategori lewat daftar samping: Display -> Audio
    { SLayout l = ArrangeFor(disp); P2P(l, 3, &px, &py); }
    b0 = backs; touch(px, py, 2); selFrame(set, disp); setState(0); selFrame(set, disp, "t_switch_out.ppm");
    assert(backs == b0 + 1 && s_switchParent == set && s_switchTo == 3); setState(1);
    // game menghapus layar, Options kembali di atas: digambar sebagai bingkai pengaturan, lalu fungsi Audio dijalankan
    frame(set, "t_switch_mid.ppm"); assert(acted[3] == 1 && Selected(set) == 3 && SettingsMorph(set));
    for (int i = 0; i < 3; i++) frame(set);
    uint8_t* aud = selScreen(0x826158, {rowObj(kSelSetting, "SFX Volume", 5), rowObj(kSelRadio, "Radio Station", 14), rowObj(kSelSetting, "Radio Auto-Tune", 4)});
    selFrame(set, aud); assert(!SettingsMorph(set)); selFrame(set, aud); selFrame(set, aud, "t_audio_in.ppm");
    for (int i = 0; i < 8; i++) selFrame(set, aud);
    selFrame(set, aud, "t_audio.ppm");
    { // kembali dari kategori: Options tidak berhenti, langsung keluar ke menu
      int px2, py2, b1 = backs, sum = acted[0] + acted[1] + acted[2] + acted[3] + acted[4];
      D2P(50, 46, &px2, &py2); touch(px2, py2, 2); selFrame(set, aud); setState(0); selFrame(set, aud); setState(1);
      assert(backs == b1 + 1);
      frame(set, "t_exit.ppm"); assert(backs == b1 + 2 && sum == acted[0] + acted[1] + acted[2] + acted[3] + acted[4]);
      frame(set); assert(backs == b1 + 2); // sekali saja
      // masuk lagi dari menu: kategori yang disorot langsung dibuka
      frame(title); Selected(set) = 1; int a1 = acted[1]; frame(set); assert(acted[1] == a1 + 1);
      frame(set); assert(acted[1] == a1 + 1);
    }
    // layar pengaturan tanpa induk Options (misalnya dibuka dari tempat lain): tanpa daftar samping
    depth = 0; push(aud); frameAt(0x826158 + 16, aud, "t_noside.ppm");
    // banyak baris: tinggi baris mengecil sampai batas yang masih nyaman ditekan, sesudah itu digeser
    std::vector<uint8_t*> many; for (int i = 0; i < 14; i++) many.push_back(rowObj(kSelSetting, "Long Option Name That Keeps Going On", i % 2 ? 4 : 3));
    uint8_t* big = selScreen(0x825FE8, many); for (int i = 0; i < 8; i++) selFrame(set, big); selFrame(set, big, "t_many.ppm");
    { SLayout l = ArrangeFor(big); assert(l.rowMax > 0 && fabsf(RowY(l, l.rows) - l.rowMax - l.rowView1) < 1); }
    // mode pengaturan baru mati: geometri asli dipakai
    s_installed = false; assert(G_Left(disp) == 245.f); s_installed = true; assert(G_Left(disp) != 245.f);

    // ===== Pause gabungan =====
    {
        static uint16_t gxt[550], gxt2[550]; static uint16_t bar; static uint8_t briefs[960];
        static int legendN = 9, legendDrawn; static int mapRenders, mapUpdates, opens[5], mapW, ptrX, loadedSlot = -1, deleted = -1, populated; static int slotSt[9] = {0, 0, 1, 1, 1, 1, 1, 1, 0}; static uint16_t slotNames[9 * 260]; static int skip = 0; static float wrect[4]; static void* widgets[200]; static uint8_t widget[64];
        static std::vector<std::vector<uint16_t>> btxt;
        auto W = [](uint16_t* d, const char* s) { while (*s) *d++ = (uint8_t)*s++; *d = 0; };
        struct M {
            static int statLine(int i, unsigned char cat) {
                if (i == 99999) return 30;
                static uint16_t* g; static uint16_t* g2; g = gxt; g2 = gxt2;
                if (i % 7 == 3) { g[0] = 0; return 0; }
                char b[64]; snprintf(b, sizeof b, "%s stat number %d", cat == 2 ? "Weapon" : "Player", i);
                uint16_t* d = g; for (const char* c = b; *c; c++) *d++ = (uint8_t)*c; *d = 0;
                snprintf(b, sizeof b, "%d", i * 137); d = g2; for (const char* c = b; *c; c++) *d++ = (uint8_t)*c; *d = 0;
                if (i == 1) bar = 22;
                return 0;
            }
            static float statValue(unsigned short) { return 640; }
            static void insNum(const uint16_t* s, int, int, int, int, int, int, uint16_t* d) { while (*s) *d++ = *s++; *d = 0; }
            static void insStr(uint16_t*, const uint16_t*) {}
            static void mapRender() {
                mapRenders++;
                // peta asli dari OBB: asal +0x7C/+0x80, setengah lebar +0x78, 448 = tinggi layar
                static Ras* m = loadRas("map"); const float k = SH / 448.f, half = *(float*)(gm + 0x78), ox = (*(float*)(gm + 0x7C) - half) * k, oy = (*(float*)(gm + 0x80) - half) * k, sz = 2 * half * k;
                if (raster) for (int y = 0; y < SH; y++) for (int x = 0; x < SW; x++) { float c[4]; sample(m, (x + 0.5f - ox) / sz, (y + 0.5f - oy) / sz, c); for (int q = 0; q < 3; q++) fb[(y * SW + x) * 3 + q] = c[q]; }
                // legenda dan nama daerah dipanggil seperti di game; alamat kembalinya ditiru lewat s_testRet
                static const char* L[] = {"You", "CJ", "Sweet", "Ryder", "Ammu-Nation", "Mod Garage", "Pay 'n' Spray", "Burger Shot", "Gym", "Safe House", "Barber", "Tattoo Parlour", "Restaurant"};
                static std::vector<std::vector<uint16_t>> lt; if (lt.empty()) for (auto* c : L) { std::vector<uint16_t> v; for (; *c; c++) v.push_back((uint8_t)*c); v.push_back(0); lt.push_back(v); }
                assert(s_capture);
                for (int i = 0; i < legendN; i++) { if (s_legText < 40) LabelW(lt[i % 13].data(), s_leg[s_legText++].text, 40, false); s_leg[s_legN++].id = i; }
            }
            static void populate(bool) { populated++; }
            static bool del(int s) { deleted = s; slotSt[s] = 1; return true; }
            static void loadSel(void* p) { loadedSlot = *(int*)((uint8_t*)p + 0x10); }
            static void mapUpdate(float) {
                mapUpdates++; mapW = rs[2]; { float& y = *(float*)(gm + 0x80); const float half = *(float*)(gm + 0x78); if (y - half > 0) y = half; if (y + half < 448) y = 448 - half; }
                                int x = 500, y = 600; void (*gp)(int, int*, int*, float*) = *(void (**)(int, int*, int*, float*))(B + 0x844338); gp(0, &x, &y, nullptr); ptrX = y; }
            static void ptr(int, int* x, int* y, float*) { *x = 500; *y = 600; }
            static void setRect(void*, const float* r) { memcpy(wrect, r, 16); }

            static void o0() { opens[0]++; } static void o1() { opens[1]++; } static void o2() { opens[2]++; } static void o3() { opens[3]++; } static void o4() { opens[4]++; }
        };
        syms["_ZN6CStats17ConstructStatLineEih"] = (void*)M::statLine; syms["_ZN6CStats12GetStatValueEt"] = (void*)M::statValue;
        syms["gGxtString"] = gxt; syms["gGxtString2"] = gxt2; syms["_ZN6CStats21m_ThisStatIsABarChartE"] = &bar;
        syms["_ZN9CMessages14PreviousBriefsE"] = briefs; syms["_ZN9CMessages20InsertNumberInStringEPtiiiiiiS0_"] = (void*)M::insNum;
        syms["_ZN9CMessages20InsertStringInStringEPtS0_"] = (void*)M::insStr; syms["_Z14Menu_MapRenderv"] = (void*)M::mapRender;
        syms["_ZN14SettingsScreen16OnAdjustControlsEv"] = (void*)M::o0; syms["_ZN14SettingsScreen13OnGameOptionsEv"] = (void*)M::o1;
        syms["_ZN14SettingsScreen16OnDisplayOptionsEv"] = (void*)M::o2; syms["_ZN14SettingsScreen14OnSoundOptionsEv"] = (void*)M::o3;
        syms["_ZN14SettingsScreen17OnLanguageOptionsEv"] = (void*)M::o4;
        syms["_ZN19CGenericGameStorage8ms_SlotsE"] = slotSt; syms["_ZN19CGenericGameStorage15ms_SlotFileNameE"] = slotNames; syms["GameToSKip"] = &skip;
        syms["_ZN10SaveScreen19SaveScreenSelection4SaveEv"] = (void*)+[](void* p) { extern int g_savedSlot; g_savedSlot = *(int*)((uint8_t*)p + 0x10); };
        syms["_Z18Menu_PopulateSavesb"] = (void*)M::populate; syms["_Z15Menu_DeleteSloti"] = (void*)M::del; syms["_ZN10LoadScreen19LoadScreenSelection4LoadEv"] = (void*)M::loadSel;
        W(slotNames + 0 * 260, "The Green Sabre"); W(slotNames + 1 * 260, "Los Desperados"); W(slotNames + 8 * 260, "Burning Desire");
        widgets[150] = widget; syms["_ZN15CTouchInterface10m_pWidgetsE"] = widgets; syms["_ZN7CWidget13SetScreenRectERK5CRect"] = (void*)M::setRect; syms["RsGlobal"] = rs;
        T("FES_PLA", "Player"); T("FES_MON", "Money"); T("FES_WEA", "Weapons"); T("FES_CRI", "Crimes"); T("FES_GAN", "Gangs"); T("FES_ACH", "Achievements"); T("FES_MIS", "Missions"); T("FES_MSC", "Misc");
        const char* bt[] = {"Go to the Ammu-Nation and buy a ~g~pistol~s~.", "Big Smoke wants you to meet him at the alley. Use the ~h~map~s~ to find the spot, and do not get spotted by the Ballas on the way.", "Get in the car."};
        for (int i = 0; i < 3; i++) { std::vector<uint16_t> v; for (const char* c = bt[i]; *c; c++) v.push_back((uint8_t)*c); v.push_back(0); btxt.push_back(v); }
        for (int i = 0; i < 3; i++) *(const uint16_t**)(briefs + i * 48 + 8) = btxt[i].data();
        *(void**)(B + 0x843C50) = B + 0x368A58; *(void**)(B + 0x845E90) = B + 0x6CDEB0; *(void**)(B + 0x8430F8) = B + 0x526E78; *(void**)(B + 0x844338) = B + 0x326FEC; *(void**)(B + 0x8493C0) = B + kShade; static uint16_t zone[] = {'L','o','s',' ','S','a','n','t','o','s',0}; syms["_ZN10CPlaceName9GetForMapEff"] = (void*)+[](void*, float, float) { return (const uint16_t*)zone; }; syms["_ZN12CUserDisplay9PlaceNameE"] = gxt; static float opacity = 1; syms["mapModeOpacity"] = &opacity; *(float*)(gm + 0x78) = 1000; *(float*)(gm + 0x7C) = -400; *(float*)(gm + 0x80) = -400; *(void**)(B + 0x8268A0) = B + 0x35B510;
        for (uint32_t a : {0x524BD4u, 0x526430u, 0x526940u, 0x528068u}) *(uint32_t*)(B + a) = 0x54000420;
        assert(HubInstall()); assert(patched == 4 && *(uint32_t*)(B + 0x526940) == 0x14000021); o_mapUpdate = M::mapUpdate; o_pointer = M::ptr; o_legend = [](int, int, int) { legendDrawn++; }; assert(*(void**)(B + 0x845E90) == (void*)Print_Hook && *(void**)(B + 0x8430F8) == (void*)Legend_Hook);
        void (*mapUpd)(float) = *(void (**)(float))(B + 0x843C50);
        uint8_t* p = screenObj(0x825AB0, {"FEP_RES", "FEP_OPT", "FEH_STA", "FEH_BRI", "FEP_STG", "FEP_QUI"}); p[0x15] = 1;
        auto render = [&](const char* out) { fb.assign(SW * SH * 3, 0); void (*r)(uint8_t*) = *(void (**)(uint8_t*))(B + 0x846FE8); r(gm); if (out) save(out); };
        // mode peta: game memanggil Menu_MapUpdate, bukan Update layar
        auto mapFrame = [&](const char* out = nullptr) { depth = 0; push(p); mapUpd(1 / 30.f); render(out); };
        const SLayout l = PanelLayout(p);
        assert(l.hub && l.side.count == 0 && PanelLayout(p, 1).side.count == 5 && PanelLayout(p, 1).side.first == 1);
        { // jarak semua tombol bar sama, memenuhi lebar layar
          Bar b; PanelBar(l, 0, b); assert(b.n == 7 && b.it[0].x == 0 && fabsf(b.it[6].x + b.it[6].w - GfxWidth()) < 0.1f);
          for (int i = 0; i < 7; i++) { const float in = b.it[i].icon >= 0 ? 54 : TextWidth(kFontPrice, b.it[i].text, b.size); assert(fabsf((b.it[i].w - in) / 2 - b.pad) < 0.01f); if (i) assert(fabsf(b.it[i].x - b.it[i - 1].x - b.it[i - 1].w - 4) < 0.01f); } }
        auto side = [&](int i, int* px, int* py) { P2P(PanelLayout(p), i, px, py); };
        int px, py, b0 = backs;
        gm[0x8D] = 0; setState(1);
        frame(p); assert(gm[0x8D] == 1 && HubCurrent() == 0 && mapRenders == 1);
        for (int i = 0; i < 10; i++) mapFrame();
        assert(mapUpdates == 10);
        const float u = 448.f * kBarH / 720; float& oy = *(float*)(gm + 0x80);
        assert(rs[2] == SW && mapW == SW && (int)wrect[0] == 0 && fabsf(wrect[3] - kBarH * SH / 720) < 1 && fabsf(oy - (-400 + u / 2)) < 1e-3f);
        assert(legendDrawn > 0 && !strcmp(s_zone, "Los Santos"));
        mapFrame("t_hub_map.ppm"); legendN = 26; mapFrame("t_hub_map26.ppm"); legendN = 0; mapFrame(); legendN = 9;
        oy = 5000; mapFrame(); mapFrame(); assert(fabsf(oy - 1000 - u) < 0.01f && ptrX == 600 - (int)(kBarH * SH / 720.f + 0.5f)); mapFrame("t_hub_map_utara.ppm"); // mentok utara: tepi peta = bawah bar
        oy = -5000; mapFrame(); mapFrame(); assert(fabsf(oy + 1000 - 448) < 0.01f && ptrX == 600); // mentok selatan: tepi peta = bawah layar
        oy = -400;
        // geser peta di panel: diteruskan ke game
        D2P(700, 400, &px, &py); touch(px, py, 2); int u0 = mapUpdates; mapFrame(); setState(0); mapFrame(); setState(1); assert(mapUpdates == u0 + 2 && HubCurrent() == 0);
        // ketuk Stats di kolom kiri saat peta tampil: peta tidak menerima jari itu
        side(6, &px, &py); touch(px, py, 2); u0 = mapUpdates; mapFrame(); setState(3); mapFrame(); setState(0); mapFrame();
        assert(mapUpdates == u0 && HubCurrent() == 6 && gm[0x8D] == 0); setState(1);
        for (int i = 0; i < 6; i++) frame(p);
        frame(p, "t_hub_stats.ppm");
        assert(gm[0x8D] == 0);
        // tab Weapons
        D2P(150, kListTop + 4 + 2.4f * StatStep(), &px, &py);
        touch(px, py, 2); frame(p); assert(*(int*)(gm + 0xC0) == 0); setState(0); frame(p); setState(1); assert(s_statCat == 2);
        // geser daftar ke atas
        D2P(700, 500, &px, &py); touch(px, py, 2); frame(p); D2P(700, 300, &px, &py); touch(px, py, 3); frame(p); setState(0); frame(p); setState(1);
        assert(s_scroll > 150); frame(p, "t_hub_stats2.ppm");
        // Brief
        side(7, &px, &py); touch(px, py, 2); frame(p); setState(0); frame(p); setState(1); assert(HubCurrent() == 7 && s_scroll == 0);
        for (int i = 0; i < 6; i++) frame(p);
        frame(p, "t_hub_brief.ppm");
        // Game: layar isi dibuka langsung dari pause
        side(1, &px, &py); touch(px, py, 2); frame(p); setState(0); frame(p); setState(1); assert(opens[0] == 1 && HubCurrent() == 1); // tab Options: kategori pertama
        { uint8_t* ctl = selScreen(0x825C00, {rowObj(kSelSetting, "Traffic Mode", 3)}); for (int i = 0; i < 3; i++) selFrame(p, ctl);
          P2P(ArrangeFor(ctl), 2, &px, &py); touch(px, py, 2); selFrame(p, ctl); setState(0); selFrame(p, ctl); setState(1); frame(p); assert(opens[1] == 1 && HubCurrent() == 2); }
        uint8_t* game = selScreen(0x825FE8, {rowObj(kSelSetting, "Traffic Mode", 3), rowObj(kSelSetting, "Frame Limiter", 4), rowObj(kSelAction, "Restore Defaults", 0)});
        for (int i = 0; i < 8; i++) selFrame(p, game);
        { SLayout g = ArrangeFor(game); assert(g.hub && g.side.count == 5 && g.sideCurrent == 2 && HubOptionsPos() == 2); }
        selFrame(p, game, "t_hub_game.ppm");
        // pindah ke Audio dari daftar kiri layar isi
        P2P(ArrangeFor(game), 4, &px, &py); b0 = backs; touch(px, py, 2); selFrame(p, game); setState(0); selFrame(p, game); setState(1);
        assert(backs == b0 + 1 && s_switchParent == p && s_switchTo == 4);
        depth = 0; push(p); render("t_hub_switch.ppm"); assert(SettingsPeekSwitch(p) == 4); // pause digambar sebelum Update-nya: sorotan sudah Audio
        frame(p); assert(opens[3] == 1 && HubCurrent() == 4 && backs == b0 + 1);
        // tombol kembali di layar isi: pause tidak berhenti, langsung lanjut main
        D2P(50, 46, &px, &py); b0 = backs; touch(px, py, 2); selFrame(p, game); setState(0); selFrame(p, game); setState(1);
        assert(backs == b0 + 1); frame(p); assert(backs == b0 + 2);
        // Load Save Data: daftar slot di panel
        side(8, &px, &py); int a4 = acted[4]; touch(px, py, 2); frame(p); setState(0); frame(p); setState(1);
        assert(acted[4] == a4 && HubCurrent() == 8 && populated == 1);
        for (int i = 0; i < 6; i++) frame(p);
        frame(p, "t_hub_load.ppm");
        { const float rowH = SlotRowH(9), x1 = LoadRows().x1;
          auto tap = [&](float x, float y) { int qx, qy; D2P(x, y, &qx, &qy); touch(qx, qy, 2); frame(p); setState(0); frame(p); setState(1); };
          tap(300, kLoadTop + rowH * 1.5f); assert(s_confirm == 1 && !s_confirmDelete); frame(p, "t_hub_load_confirm.ppm");
          tap(x1 - 300, kLoadTop + rowH * 1.5f); assert(s_confirm == -1 && loadedSlot == -1);     // batal
          tap(300, kLoadTop + rowH * 3.5f); assert(s_confirm == -1);                      // slot kosong
          tap(x1 - 70, kLoadTop + rowH * 2.5f); assert(s_confirm == 2 && s_confirmDelete); frame(p, "t_hub_delete.ppm");
          tap(x1 - 100, kLoadTop + rowH * 2.5f); assert(deleted == 1 && populated == 2 && s_confirm == -1);
          tap(300, kLoadTop + rowH * 0.5f); tap(x1 - 100, kLoadTop + rowH * 0.5f); assert(loadedSlot == 8); }
        // Exit Game: menu awal dibuka di atas pause
        { struct E { static void ctor(void* t, bool a, bool b) { ((uint8_t*)t)[0x14] = a; ((uint8_t*)t)[0x15] = b; }
                     static void addAll(void* t) { Item* it = (Item*)calloc(4, sizeof(Item)); const char* k[] = {"FEP_RES", "FEP_STG", "FEP_OPT", "FEP_QUI"};
                         for (int i = 0; i < 4; i++) { it[i].key = k[i]; it[i].action = acts[i]; } *(int*)((uint8_t*)t + 0x5C) = 4; *(Item**)((uint8_t*)t + 0x60) = it; }
                     static void add(void* m, void* t, bool) { *(void**)((uint8_t*)m + 0x30) = t; } };
          s_flowCtor = E::ctor; s_addAll = E::addAll; s_addScreen = E::add;
          side(9, &px, &py); touch(px, py, 2); frame(p); setState(0); frame(p); setState(1);
          uint8_t* t = *(uint8_t**)(gm + 0x30); *(uint8_t**)(gm + 0x30) = nullptr;
          assert(t && KindOf(t) == kMain && !t[0x15] && Count(t) == 4);
          playing = true;
          auto tframe = [&](const char* out = nullptr) { depth = 0; push(p); push(t); s_drawn = t; void (*u)(uint8_t*, float) = *(void (**)(uint8_t*, float))(B + 0x825AC0); u(t, 1 / 30.f); render(out); };
          for (int i = 0; i < 6; i++) tframe();
          tframe("t_exit_title.ppm");
          int r0 = resumes; D2P(50, 46, &px, &py); touch(px, py, 2); tframe(); setState(0); tframe(); setState(1); assert(resumes == r0 + 1);
          keyst = 3; tframe(); keyst = 0; assert(resumes == r0 + 2);   // back HP
          playing = false; keyst = 3; int u0 = origUpdate; tframe(); keyst = 0; assert(resumes == r0 + 2); (void)u0; // menu awal biasa: tidak diubah
          // ===== Panel Start Game di menu awal =====
          static int newGames; struct NG { static void f() { newGames++; } }; s_newGame = NG::f;
          tframe(); tframe("t_title3.ppm");
          assert(s_layout.count == 3);                       // Resume disembunyikan
          auto ttap = [&](float x, float y) { int qx, qy; D2P(x, y, &qx, &qy); touch(qx, qy, 2); tframe(); setState(0); tframe(); setState(1); };
          ttap(200, s_layout.top + s_layout.step * 0.5f); // START GAME
          assert(TitleLoadActive(t) && s_card == 1 && populated >= 3);
          tframe(); tframe("t_title_resume.ppm");
          { CardLayout c = CardArrange(kResumeMsg, 2); int a0 = acted[0]; ttap(c.bx[1] + 20, c.by + 20); assert(acted[0] == a0 + 1 && !TitleLoadActive(t)); }
          ttap(200, s_layout.top + s_layout.step * 0.5f);
          { CardLayout c = CardArrange(kResumeMsg, 2); ttap(c.bx[0] + 20, c.by + 20); assert(s_card == 0 && TitleLoadActive(t)); }
          tframe("t_title_load.ppm");
          { Bar nb; SlotBar(nb, "FEP_STG", "Start Game", true); ttap(nb.it[2].x + 50, 40); assert(s_card == 2); tframe("t_title_new.ppm");
            CardLayout c = CardArrange(kNewMsg, 2); ttap(c.bx[1] + 20, c.by + 20); assert(newGames == 1 && !TitleLoadActive(t)); }
          ttap(200, s_layout.top + s_layout.step * 0.5f);
          { CardLayout c = CardArrange(kResumeMsg, 2); ttap(c.bx[0] + 20, c.by + 20); }
          ttap(50, 46); assert(!TitleLoadActive(t));     // tombol kembali
          ttap(200, s_layout.top + s_layout.step * 0.5f);
          keyst = 3; tframe(); assert(TitleLoadActive(t) && s_card == 0); tframe(); assert(TitleLoadActive(t)); keyst = 0; tframe(); // back HP: tutup kartu, sekali saja
          keyst = 3; tframe(); keyst = 0; assert(!TitleLoadActive(t));
        }
        // kembali ke Map, lalu tombol back HP di peta (game mematikan mode peta) = lanjut main
        side(0, &px, &py); touch(px, py, 2); frame(p); setState(0); frame(p); setState(1); assert(HubCurrent() == 0 && gm[0x8D] == 1);
        b0 = backs; gm[0x8D] = 0; frame(p); assert(backs == b0 + 1);
        // tombol kembali di kolom kiri saat peta tampil
        gm[0x8D] = 1; s_mapOn = true; b0 = backs; D2P(50, 46, &px, &py); touch(px, py, 2); mapFrame(); setState(0); mapFrame(); setState(1); assert(backs == b0 + 1 && gm[0x8D] == 0);
        // pause baru: mulai lagi dari Map
        uint8_t* p2 = screenObj(0x825AB0, {"FEP_RES", "FEP_OPT", "FEH_STA", "FEH_BRI", "FEP_STG", "FEP_QUI"}); p2[0x15] = 1;
        s_cat = 7; frame(p2); assert(HubCurrent() == 0 && gm[0x8D] == 1);
        // pause ditutup lalu dibuka lagi di alamat memori yang sama: tetap mulai dari Map
        testClock += 0.03; frame(p2); testClock += 0.03; s_cat = kHBrief; SetMap(false); frame(p2); assert(HubCurrent() == PosOf(kHBrief));
        testClock += 5; *(float*)(p2 + 0x10) = 0; frame(p2); frame(p2); assert(HubCurrent() == 0 && gm[0x8D] == 1);
        gm[0x8D] = 0;
    }
    modsTest(set);
    // ===== Layar Save safehouse =====
    {
        assert(*(void**)(B + 0x8268A0) == (void*)SaveUpdate_Hook);
        static int saveUpd; o_saveUpdate = [](uint8_t* s, float) { saveUpd++; float& a = *(float*)(s + 0x10); if (a < 1) a += 0.25f; };
        *(void**)(B + 0x826890 + 9 * 8) = (void*)onBack;
        uint8_t* sv = (uint8_t*)calloc(1, 0x100); *(uintptr_t*)sv = (uintptr_t)B + 0x826890; sv[0x14] = 1;
        auto sframe = [&](const char* out = nullptr) { depth = 0; push(sv); frameAt(0x8268A0, sv, out); };
        for (int i = 0; i < 6; i++) sframe();
        sframe("t_save.ppm");
        const LoadArea A = LoadRows(); const float rowH = SlotRowH(8);
        auto stap = [&](float x, float y) { int qx, qy; D2P(x, y, &qx, &qy); touch(qx, qy, 2); sframe(); setState(0); sframe(); setState(1); };
        g_savedSlot = -1;
        stap(A.x0 + 300, kLoadTop + rowH * 2.5f); assert(g_savedSlot == 2);                 // slot kosong: langsung
        g_savedSlot = -1;
        stap(A.x0 + 300, kLoadTop + rowH * 0.5f); assert(g_savedSlot == -1 && s_confirm == 0); // slot berisi: tanya
        sframe("t_save_confirm.ppm");
        stap(A.x1 - 100, kLoadTop + rowH * 0.5f); assert(g_savedSlot == 0);
        int b0 = backs; stap(50, 46); assert(backs == b0 + 1);
    }
    // ===== Popup Yes/No dan OK =====
    {
        *(void**)(B + 0x826A68) = B + 0x35B510; *(void**)(B + 0x826B20) = B + 0x35B510;
        assert(PopupInstall());
        static int yes, no, ok, popUpd;
        struct P { static void upd(uint8_t* s, float) { popUpd++; float& a = *(float*)(s + 0x10); if (a < 1) a += 0.25f; }
                   static void y(uint8_t*, int) { yes++; } static void n(uint8_t*, int) { no++; } static void o(uint8_t*, int) { ok++; } };
        o_yesNoUpdate = o_okUpdate = P::upd;
        T("FET_LG", "Load Game"); T("FESZ_QL", "Are you sure you want to load this game? All unsaved progress in your current game will be lost.");
        T("FEM_YES", "Yes"); T("FEM_NO", "No"); T("FEM_OK", "OK"); T("FES_LCE", "Load failed. The save file may be damaged.");
        auto act = [&](const char* key, void (*fn)(uint8_t*, int)) { uint8_t* r = (uint8_t*)calloc(1, 0x20); *(uintptr_t*)r = (uintptr_t)B + 0x825F38; *(const char**)(r + 8) = key; *(void**)(r + 0x10) = (void*)fn; return r; };
        auto popup = [&](uint32_t vt, const char* title, const char* msg, std::vector<uint8_t*> rows) {
            uint8_t* s = (uint8_t*)calloc(1, 0x100); *(uintptr_t*)s = (uintptr_t)B + vt; s[0x14] = 1;
            *(const char**)(s + 0x18) = title; *(const char**)(s + 0x60) = msg;
            uint8_t** list = (uint8_t**)calloc(rows.size(), 8); for (size_t i = 0; i < rows.size(); i++) list[i] = rows[i];
            *(int*)(s + 0x24) = rows.size(); *(uint8_t***)(s + 0x28) = list; return s; };
        uint8_t* title = screenObj(0x825AB0, {"FEP_RES", "FEP_STG", "FEP_OPT", "FEP_QUI"});
        uint8_t* yn = popup(0x826A58, "FET_LG", "FESZ_QL", {act("FEM_NO", P::n), act("FEM_YES", P::y)});
        auto pframe = [&](uint8_t* s, const char* out = nullptr) { depth = 0; push(title); push(s); frameAt((uint32_t)(*(uintptr_t*)s - (uintptr_t)B) + 16, s, out); };
        int r0 = origRender;
        for (int i = 0; i < 6; i++) pframe(yn);
        assert(origRender == r0);
        pframe(yn, "t_popup_yesno.ppm");
        CardLayout pl = PArrange(yn); int px, py;
        D2P(pl.bx[1] + pl.bw[1] / 2, pl.by + pl.bh / 2, &px, &py); touch(px, py, 2); pframe(yn); setState(3); pframe(yn, "t_popup_held.ppm"); setState(0); pframe(yn); setState(1);
        assert(yes == 1 && no == 0);
        D2P(pl.bx[0] + pl.bw[0] / 2, pl.by + pl.bh / 2, &px, &py); touch(px, py, 2); pframe(yn); setState(0); pframe(yn); setState(1);
        assert(no == 1 && yes == 1);
        // ketuk di luar tombol: tidak terjadi apa-apa, Update game tetap jalan tanpa sentuhan
        int u0 = popUpd; D2P(40, 40, &px, &py); touch(px, py, 2); pframe(yn); setState(0); pframe(yn); setState(1); assert(no == 1 && yes == 1 && popUpd > u0);
        uint8_t* okp = popup(0x826B10, "FET_LG", "FES_LCE", {act("FEM_OK", P::o)});
        for (int i = 0; i < 6; i++) pframe(okp);
        pframe(okp, "t_popup_ok.ppm");
        pl = PArrange(okp); D2P(pl.bx[0] + pl.bw[0] / 2, pl.by + pl.bh / 2, &px, &py); touch(px, py, 2); pframe(okp); setState(0); pframe(okp); setState(1); assert(ok == 1);
    }
    // ===== Layar loading =====
    {
        static uint8_t scene[16] = {0, 0, 0, 0, 0, 0, 0, 0, 1}, legal; static float pct = 0; static int shows, splashes;
        struct L { static bool cb(void*) { return true; } static void ce(void*) {} static void sh(void*) { shows++; } static void v() {} static void g(unsigned char) {}
                   static void sp() { splashes++; } };
        syms["Scene"] = scene; syms["_Z19RwCameraBeginUpdateP8RwCamera"] = (void*)L::cb; syms["_Z17RwCameraEndUpdateP8RwCamera"] = (void*)L::ce;
        syms["_Z18RsCameraShowRasterP8RwCamera"] = (void*)L::sh; syms["_Z14DefinedState2dv"] = (void*)L::v; syms["_Z23emu_DropAltRenderTargetv"] = (void*)L::v;
        syms["_Z12emu_GammaSeth"] = (void*)L::g; syms["_ZN14CLoadingScreen12RenderSplashEv"] = (void*)L::sp; syms["_ZN14CLoadingScreen16RenderLoadingBarEv"] = (void*)L::v;
        static uint8_t act; syms["_ZN14CLoadingScreen9m_bActiveE"] = &act;
        syms["_ZN14CLoadingScreen15m_PercentLoadedE"] = &pct; syms["_ZN14CLoadingScreen14m_bLegalScreenE"] = &legal;
        for (int i = 0; i < 4; i++) ((uint32_t*)(B + 0x520370))[i] = kDisplayWords[i];
        assert(LoadingInstall());
        assert(((uint32_t*)(B + 0x520370))[0] == 0x58000050 && ((uint32_t*)(B + 0x520370))[1] == 0xD61F0200);
        assert(*(uint64_t*)(B + 0x520378) == (uint64_t)(uintptr_t)&Display);
        legal = 1; // tidak berpengaruh
        for (int i = 0; i <= 20; i++) { pct = i * 3.1f; fb.assign(SW * SH * 3, 0); Display(); }
        save("t_loading.ppm"); assert(shows == 21 && splashes == 0);
        // frame menu tanpa layar saat pemuatan diminta
        {
          depth = 0; *(int*)(gm + 0x24) = 0; int r0 = origRender; gm[0x6D] = 1; fb.assign(SW * SH * 3, 0);
          (*(void (**)(uint8_t*))(B + 0x846FE8))(gm); save("t_loading_menu.ppm"); assert(origRender == r0);
          gm[0x6D] = 0; act = 1; (*(void (**)(uint8_t*))(B + 0x846FE8))(gm); assert(origRender == r0);
          act = 0; (*(void (**)(uint8_t*))(B + 0x846FE8))(gm); assert(origRender == r0 + 1);
          // sesudah dimuat: di atas fade hitam game, memudar bersama fade
          static uint8_t fadeV; static int after; s_fadeValue = &fadeV; o_afterFade = [] { after++; };
          void (*af)() = AfterFade_Hook;
          gm[0x6D] = 1; *(int*)(gm + 0x24) = 0; (*(void (**)(uint8_t*))(B + 0x846FE8))(gm); gm[0x6D] = 0;
          fadeV = 0; af(); assert(s_phaseStart > 0 && !s_phaseBlack);  // belum hitam: tunggu
          fadeV = 255; fb.assign(SW * SH * 3, 0); af(); assert(s_phaseBlack);
          fadeV = 128; fb.assign(SW * SH * 3, 0); af(); save("t_loading_fade.ppm"); assert(s_phaseStart > 0 && s_phaseAlpha < 0.6f);
          fadeV = 255; af(); assert(s_phaseAlpha < 0.6f);              // tidak naik lagi
          fadeV = 0; af(); assert(s_phaseStart == 0 && after == 5); }
    }
    sauTest();
    hudTest();
    printf("LULUS, suara %d/%d/%d, boot %d\n", sounds[1], sounds[2], sounds[3], bootFrames);
}
