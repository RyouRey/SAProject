// Tiruan SAUtils: perilaku yang dipakai SAUI disalin dari urutan kerja sautils_2_10_x64.cpp
namespace sau {
struct Add { int id, tab, kind; char name[32]; const char* (*draw)(int, void*); void (*change)(int, int, void*); int saved; };
static std::vector<Add> adds; static std::vector<std::string> tabs; static Setting table[1200]; static int next = 36, curTab = 5, curSlider, ctors, dtors, pressed, changes, lastTab = -1;
static uint8_t* curScr; static void* rowTitles[1200];
static int add(int tab, int kind, const char* name, int v, int lo, int hi, const char** names, const char* (*draw)(int, void*) = nullptr) {
    Add a = {kind == 2 ? -1 : ++next, tab, kind, {}, draw, nullptr, v}; strncpy(a.name, name, 31); adds.push_back(a);
    if (kind != 2) table[next] = {nullptr, names, v, v, lo, hi, 0, kind == 1 ? 1 : 0};
    return a.id;
}
static void item(uint8_t* s, const char* key, void (*fn)()) {
    int& n = *(int*)(s + 0x5C); Item*& it = *(Item**)(s + 0x60); it = (Item*)realloc(it, sizeof(Item) * (n + 1)); it[n].icon = nullptr; it[n].key = key; it[n].action = fn; n++;
}
static uint8_t* rowOf(const Add& a) { return rowObj(a.kind == 2 ? kSelAction : kSelSetting, a.name, a.kind == 2 ? 0 : a.id); }
static uint8_t* screen(const char* title, int tab) {
    std::vector<uint8_t*> rows; if (tab == 5) rows.push_back(rowObj(kSelAction, "SAUtils v1.6 (64-bit)", 0));
    for (auto& a : adds) if (a.tab == tab) rows.push_back(rowOf(a));
    uint8_t* s = selScreen(0x8260A0, rows); *(const char**)(s + 0x18) = title; *(int*)(s + 0x40) = 0; return s;
}
static void openMods() { curTab = 5; *(uint8_t**)(gm + 0x30) = screen("Mods Settings", 5); lastTab = 5; }
static void openTab() { curTab = *(int*)(curScr + 0x48); lastTab = curTab; *(uint8_t**)(gm + 0x30) = screen(tabs.at(curTab - 6).c_str(), curTab); }
static void button() { pressed++; }
static bool withButton;
static void ctor(void* p) {
    uint8_t* s = (uint8_t*)p; ctors++; curScr = s; *(uintptr_t*)s = (uintptr_t)B + 0x825B90; s[0x14] = 1;
    const char* k[] = {"FEC_RED", "FEH_LOA", "FEO_DIS", "FEO_AUD", "FEO_LAN"}; for (int i = 0; i < 5; i++) item(s, k[i], acts[i]);
    item(s, "Mods settings", openMods); for (auto& t : tabs) item(s, t.c_str(), openTab); if (withButton) item(s, "Open Mod Folder", button);
}
static void dtor(uint8_t* s) { dtors++; free(*(void**)(s + 0x60)); free(s); }
static void ascii(const char* t, uint16_t* o) { if (curSlider) { for (auto& a : adds) if (a.id == curSlider && a.draw) t = a.draw(table[curSlider].value, nullptr); curSlider = 0; } while (*t) *o++ = (uint8_t)*t++; *o = 0; }
static void (*o_render)(uint8_t*, uint8_t*, V2, V2, float);
static void render(uint8_t* r, uint8_t* s, V2 a, V2 b, float c) { const int id = *(int*)(r + 0x10); if (id >= 37 && table[id].type == 1) curSlider = id; o_render(r, s, a, b, c); curSlider = 0; }
}
static void modsTest(uint8_t* set) {
    using namespace sau;
    static const uint16_t missing[] = {'?', 0}; s_textMissing = missing; s_text = [](void* a, const char* k) { auto t = textGet(a, k); return t ? t : (const uint16_t*)missing; };
    int px, py; *(uint8_t**)(gm + 0x30) = nullptr; gm[0x8E] = 1; setState(1); gm[0x8D] = 0;
    // ---- tanpa mod: tidak ada layar bayangan, tidak ada kategori tambahan
    auto pauseObj = [] { uint8_t* p = screenObj(0x825AB0, {"FEP_RES", "FEP_OPT", "FEH_STA", "FEH_BRI", "FEP_STG", "FEP_QUI"}); p[0x15] = 1; return p; };
    { uint8_t* p = pauseObj(); frame(p); assert(HubCount() == 10 && ctors == 0); gm[0x8D] = 0; }
    // ---- SAUtils dipasang sesudah SAUI
    memcpy(table, settings, sizeof settings); *(void**)(B + 0x851498) = table; *(void**)(B + 0x846C40) = (void*)ctor; *(void**)(B + 0x844008) = (void*)ascii;
    o_render = *(void (**)(uint8_t*, uint8_t*, V2, V2, float))(B + 0x825FA0); assert(o_render == RowRender_Hook); *(void**)(B + 0x825FA0) = (void*)render;
    *(void**)(B + 0x825B90 + 8) = (void*)dtor; *(void**)(B + 0x825AB0 + 8) = (void*)dtor;
    static const char* kYesNo[] = {"No", "Yes"}; static const char* kEn[] = {"~r~Disabled", "~g~Enabled"}; static const char* kMode[] = {"Off", "Low", "Medium", "Ultra"};
    static auto mul = [](int v, void*) -> const char* { static char b[32]; snprintf(b, 32, "%.2fx", v / 100.f); return b; };
    static auto unl = [](int v, void*) -> const char* { return v > 200 ? "Unlimited" : "Capped"; };
    const int fps = add(5, 0, "Show FPS counter", 1, 0, 1, kYesNo), grass = add(5, 0, "Grass quality", 2, 0, 3, kMode);
    add(5, 2, "Reload config", 0, 0, 0, nullptr);
    const int extra = add(2, 0, "Draw distance boost", 1, 0, 1, kEn), speed = add(2, 1, "Shadow distance", 150, 50, 300, nullptr, +mul);
    tabs = {"CLEO Mobile", "SkyGFX"}; const int cap = add(6, 1, "Frame limit", 250, 30, 255, nullptr, +unl); const int plain = add(6, 1, "Plain slider", 5, 0, 10, nullptr);
    static char names[60][32]; for (int i = 0; i < 40; i++) { snprintf(names[i], 32, i % 3 ? "Color filter option %d" : "Sky intensity %d", i + 1); add(7, i % 3 ? 0 : 1, names[i], i % 2, 0, i % 3 ? 1 : 10, i % 3 ? kYesNo : nullptr); }
    // baris mod di layar Display bawaan
    { std::vector<uint8_t*> r = {rowObj(kSelSetting, "Visual Quality", 3), rowObj(kSelSetting, "Shadows", 4)}; for (auto& a : adds) if (a.tab == 2) r.push_back(rowOf(a)); r.push_back(rowObj(kSelAction, "Restore Defaults", 0));
      uint8_t* d = selScreen(0x8260A0, r); *(const char**)(d + 0x18) = "FEH_DIS"; assert(SettingsScreenIndex(d) == 2); Selected(set) = 2;
      Setting* st; assert(KindOfRow(Row(d, 2), &st) == kRowToggle && st->value == 1 && st == &table[extra]); assert(KindOfRow(Row(d, 3), &st) == kRowSlider);
      char t[96]; assert(ModSliderText(Row(d, 3), d, t, sizeof t) && !strcmp(t, "1.50x")); assert(!ModSliderText(Row(d, 0), d, t, sizeof t));
      for (int i = 0; i < 8; i++) selFrame(set, d); selFrame(set, d, "m_display.ppm"); }
    // ---- pause: kategori mod muncul sendiri
    uint8_t* p = pauseObj(); for (int i = 0; i < 12; i++) frame(p);
    assert(HubCount() == 13 && ctors == 1); { char t[64]; HubLabel(6, t, 64); assert(!strcmp(t, "Mods settings")); HubLabel(7, t, 64); assert(!strcmp(t, "CLEO Mobile")); HubLabel(9, t, 64); assert(!strcmp(t, "Stats")); HubLabel(12, t, 64); assert(!strcmp(t, "Exit")); }
    frame(p, "m_hub.ppm");
    auto side = [&](int i) { P2P(PanelLayout(p), i, &px, &py); };
    auto tapHub = [&](int i) { if (HubIsOption(i)) s_lastOpt = IdAt(i); side(i); touch(px, py, 2); frame(p); setState(0); frame(p); setState(1); };
    tapHub(6); uint8_t* m = *(uint8_t**)(gm + 0x30); assert(m && lastTab == 5 && HubCurrent() == 6 && gm[0x8D] == 0); *(uint8_t**)(gm + 0x30) = nullptr;
    for (int i = 0; i < 8; i++) selFrame(p, m); assert(HubIndexOfScreen(m) == 6 && ArrangeFor(m).sideCurrent == 6); selFrame(p, m, "m_mods.ppm");
    // ketuk: Yes -> No, lalu panah kiri pada daftar
    rowCenter(m, 1, 0.9f, &px, &py); touch(px, py, 2); selFrame(p, m); setState(0);
    auto oldInput = rowInput; (void)oldInput; 
    selFrame(p, m); setState(1); assert(table[fps].value == 0);
    { SLayout l = ArrangeFor(m); D2P(l.valX0 + 13, l.rowTop + l.rowH * 2.5f, &px, &py); } touch(px, py, 2); selFrame(p, m); setState(0); selFrame(p, m); setState(1); assert(table[grass].value == 1);
    for (int i = 0; i < 2; i++) { touch(px, py, 2); selFrame(p, m); setState(0); selFrame(p, m); setState(1); } assert(table[grass].value == 3); // 1 -> 0 -> memutar ke 3
    // pindah dari layar mod ke tab mod lain lewat kolom kiri
    { SLayout l = ArrangeFor(m); P2P(l, 7, &px, &py); int b = backs; touch(px, py, 2); selFrame(p, m); setState(0); selFrame(p, m); setState(1); assert(backs == b + 1); }
    frame(p); uint8_t* c = *(uint8_t**)(gm + 0x30); assert(c && lastTab == 6 && HubCurrent() == 7); *(uint8_t**)(gm + 0x30) = nullptr; for (int i = 0; i < 8; i++) selFrame(p, c); selFrame(p, c, "m_cleo.ppm");
    { char t[96]; assert(ModSliderText(Row(c, 0), c, t, 96) && !strcmp(t, "Unlimited")); assert(!ModSliderText(Row(c, 1), c, t, 96)); (void)cap; (void)plain; (void)speed; }
    // tab dengan 40 baris: digeser
    { SLayout l = ArrangeFor(c); P2P(l, 8, &px, &py); touch(px, py, 2); selFrame(p, c); setState(0); selFrame(p, c); setState(1); }
    frame(p); uint8_t* b = *(uint8_t**)(gm + 0x30); assert(b && lastTab == 7); *(uint8_t**)(gm + 0x30) = nullptr; *(float*)(b + 0x10) = 0; for (int i = 0; i < 8; i++) selFrame(p, b);
    { SLayout l = ArrangeFor(b); assert(l.rows == 40 && l.rowMax > 1000 && l.rowTop == l.rowView0); selFrame(p, b, "m_long.ppm");
      std::vector<int> v0; for (int i = 0; i < 40; i++) v0.push_back(table[*(int*)(Row(b, i) + 0x10)].value);
      D2P(l.rowX + 100, 560, &px, &py); touch(px, py, 2); selFrame(p, b); for (int y = 520; y >= 200; y -= 40) { D2P(l.rowX + 100, y, &px, &py); touch(px, py, 3); selFrame(p, b); }
      assert(fabsf(s_rowScroll - 360) < 2 && RowSelected(b) == -1); setState(0); selFrame(p, b); setState(1); float at = s_rowScroll; for (int i = 0; i < 40; i++) selFrame(p, b); assert(s_rowScroll > at && s_rowVel == 0 && RowSelected(b) == -1);
      for (int i = 0; i < 40; i++) assert(table[*(int*)(Row(b, i) + 0x10)].value == v0[i]); // geser tidak mengubah nilai
      selFrame(p, b, "m_long2.ppm");
      // ketuk sesudah digeser kena baris yang terlihat di situ
      l = ArrangeFor(b); int row = (int)((400 - l.rowTop) / l.rowH); while (row % 3 == 0) row++; Setting* st = RowSetting(Row(b, row)); int v = st->value; rowCenter(b, row, 0.3f, &px, &py); touch(px, py, 2); selFrame(p, b); assert(RowSelected(b) == row); setState(0); selFrame(p, b); setState(1); assert(st->value == !v);
      // ketuk di judul (baris yang tergeser ke atas ada di bawahnya): tidak mengubah apa pun
      v0.clear(); for (int i = 0; i < 40; i++) v0.push_back(table[*(int*)(Row(b, i) + 0x10)].value); D2P(l.rowX + 300, 95, &px, &py); touch(px, py, 2); selFrame(p, b); setState(0); selFrame(p, b); setState(1); for (int i = 0; i < 40; i++) assert(table[*(int*)(Row(b, i) + 0x10)].value == v0[i]);
      // slider ditarik mendatar walau jari agak naik turun: tetap slider
      l = ArrangeFor(b); row = (int)((300 - l.rowTop) / l.rowH); while (row % 3) row++; st = RowSetting(Row(b, row)); const float ry = l.rowTop + (row + 0.5f) * l.rowH, sc = s_rowScroll, t0 = l.valX0, t1 = l.valX1 - 150;
      D2P(t0 + 10, ry, &px, &py); touch(px, py, 2); selFrame(p, b); D2P((t0 + t1) / 2 + 2, ry + 18, &px, &py); touch(px, py, 3); selFrame(p, b); assert(st->value == 5 && s_rowScroll == sc); setState(0); selFrame(p, b); setState(1);
      // batas akhir
      for (int k = 0; k < 12; k++) { D2P(l.rowX + 100, 600, &px, &py); touch(px, py, 2); selFrame(p, b); D2P(l.rowX + 100, 150, &px, &py); touch(px, py, 3); selFrame(p, b); setState(0); selFrame(p, b); setState(1); } l = ArrangeFor(b); assert(fabsf(s_rowScroll - l.rowMax) < 1 && fabsf(l.rowTop + 40 * l.rowH - l.rowView1) < 1);
      selFrame(p, b, "m_long3.ppm"); }
    // tombol kembali dari tab mod = lanjut main
    { int bk = backs; D2P(50, 46, &px, &py); touch(px, py, 2); selFrame(p, b); setState(0); selFrame(p, b); setState(1); frame(p); assert(backs == bk + 2); }
    // ---- item mod yang tidak membuka layar: panel tidak tertinggal kosong
    withButton = true; p = pauseObj(); for (int i = 0; i < 3; i++) frame(p); assert(HubCount() == 14); tapHub(9); assert(pressed == 1 && HubCurrent() == 0 && gm[0x8D] == 1); withButton = false; gm[0x8D] = 0;
    // ---- banyak tab: kolom kiri digeser
    for (int i = 0; i < 9; i++) tabs.push_back("Extra mod " + std::to_string(i + 1));
    p = pauseObj(); for (int i = 0; i < 12; i++) frame(p); assert(HubCount() == 22);
    tapHub(6); m = *(uint8_t**)(gm + 0x30); assert(m && HubCurrent() == 6); *(uint8_t**)(gm + 0x30) = nullptr; for (int i = 0; i < 8; i++) selFrame(p, m);
    { SLayout l = ArrangeFor(m); assert(l.side.max > 0 && l.side.count == 17); D2P(180, 600, &px, &py); touch(px, py, 2); selFrame(p, m); int bk = backs;
      for (int y = 580; y >= 200; y -= 40) { D2P(180, y, &px, &py); touch(px, py, 3); selFrame(p, m); } setState(0); selFrame(p, m); setState(1); assert(backs == bk && HubCurrent() == 6 && s_sideScroll > 100); s_sideScroll = l.side.max; selFrame(p, m, "m_side.ppm");
      l = ArrangeFor(m); P2P(l, 17, &px, &py); touch(px, py, 2); selFrame(p, m); setState(0); selFrame(p, m); setState(1); assert(backs == bk + 1); frame(p); assert(lastTab == 16 && HubCurrent() == 17 && HubOptionsPos() == 17); *(uint8_t**)(gm + 0x30) = nullptr; }
    // ---- layar Options menu awal: item mod ikut di kolom kiri
    { uint8_t* o = (uint8_t*)calloc(1, 0x100); tabs.resize(2); ctor(o); Selected(o) = 5; for (int i = 0; i < 4; i++) { s_optSeen = o; frame(o); } SLayout l = Arrange(nullptr, o, 0); assert(l.side.count == 8); frame(o, "m_options.ppm");
      P2P(l, 7, &px, &py); touch(px, py, 2); s_optSeen = o; frame(o); setState(0); frame(o); setState(1); assert(lastTab == 7); *(uint8_t**)(gm + 0x30) = nullptr; }
    // ---- dicopot: hilang sendiri
    *(void**)(B + 0x846C40) = B + 0x35A76C; *(void**)(B + 0x851498) = settings; p = pauseObj(); gm[0x8D] = 0; for (int i = 0; i < 3; i++) frame(p); assert(HubCount() == 10);
    printf("mod: layar bayangan %d dibuat, %d dihapus\n", ctors, dtors); assert(ctors - 1 - dtors == 1);
    // ---- IMG: tabel SAUtils digabung ke LimitAdjustment
    { static int inits; o_imgInit = [] { inits++; }; s_files = 0x1111; s_addImg = 0x7ABCDE1234; s_filesCmp = 0xF1007A7F; *(uintptr_t*)(B + 0x8453A8) = s_addImg; *(uintptr_t*)(B + 0x84B5D0) = 0x2222; *(uint32_t*)(B + 0x55768C) = 5;
      ImgInit_Hook(); assert(inits == 1 && *(uintptr_t*)(B + 0x84B5D0) == 0x1111 && *(uint32_t*)(B + 0x55768C) == 0xF1007A7F && ((uint32_t*)(B + 0x39155C))[3] == 0xD61F0200);
      *(uint32_t*)(B + 0x39155C) = 7; ImgInit_Hook(); assert(*(uint32_t*)(B + 0x39155C) == 7); }
}
