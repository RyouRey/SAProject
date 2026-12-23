// SAUtils di dalam ModernUI: AML tiruan, isi libGTASA.so asli (kalau ada, lewat MU_GTASA) untuk memeriksa semua titik patch
namespace aml {
static int one; static void* listPtr = &one; static sa::ModInfo* info; static void* iface; static bool taken; static std::vector<std::string> told, hooks;
struct Obj { void** vt; }; static bool hook(void*, void* f, void* to, void** orig) { hooks.push_back("x"); *orig = f; (void)to; return true; }
static void* vt[8] = {0, 0, 0, 0, 0, 0, (void*)hook, 0}; static Obj obj = {vt};
}
extern "C" { void* modlist = &aml::one; bool _ZN8ModsList6AddModEP7ModInfoPvPKc(void*, void* i, void* h, const char*) { assert(h); if (aml::taken) return false; aml::info = (sa::ModInfo*)i; return true; }
void CreateInterface(const char* n, void* p) { assert(!strcmp(n, "SAUtils")); aml::iface = p; } void* GetInterface(const char* n) { return strcmp(n, "AMLInterface") ? nullptr : &aml::obj; }
void _ZN8ModsList16OnInterfaceAddedEPKcPKv(void*, const char* n, const void* p) { assert(p == aml::iface); aml::told.push_back(n); } }
namespace st {
static int destroyed, pushes, changedCalls, lastOld, lastNew, clicks, tabClicks, widgetCalls, rwCalls, dbLoads, playerPre, playerPost, imgInits; static void* lastData; static std::vector<std::string> imgs; static uint8_t tex[0x80]; static uint16_t missing[2] = {'?', 0};
static void addRow(uint8_t* s, void* r) { int& cap = *(int*)(s + 0x20); int& n = *(int*)(s + 0x24); void**& d = *(void***)(s + 0x28); if (n + 1 > cap) { void** q = (void**)malloc((n + 4) * 8); if (d) { memcpy(q, d, n * 8); free(d); } d = q; cap = n + 4; } d[n++] = r; }
static uint8_t* row(uint32_t vt, const char* tag, int id) { uint8_t* r = (uint8_t*)calloc(1, 0x28); *(uintptr_t*)r = (uintptr_t)B + vt; *(const char**)(r + 8) = tag; *(int*)(r + 0x10) = id; return r; }
static void charCtor(uint8_t* s, const char* t, bool back) { *(const char**)(s + 0x18) = t; s[0x14] = back; memset(s + 0x48, 0, 0x18); }
template <uint32_t VT, bool RTD> static void* scr(uint8_t* s) { memset(s, 0, 0x60); charCtor(s, VT == 0x8260A0 ? "FEH_DIS" : "FEH_LOA", true); *(uintptr_t*)s = (uintptr_t)B + VT; addRow(s, row(kSelSetting, "FEM_ON", 4)); if (RTD) addRow(s, row(kSelAction, "MOB_RTD", 0)); return s; }
static void destroy(uint8_t* s) { destroyed++; void** d = *(void***)(s + 0x28); for (int i = 0; i < *(int*)(s + 0x24); i++) free(d[i]); free(d); }
static void push(uint8_t* s, bool) { pushes++; *(uint8_t**)(gm + 0x30) = s; }
static void item(uint8_t* s, const char* k, void (*fn)()) { unsigned& n = *(unsigned*)(s + 0x5C); Item*& it = *(Item**)(s + 0x60); it = (Item*)realloc(it, sizeof(Item) * (n + 1)); it[n] = {nullptr, k, fn}; *(unsigned*)(s + 0x58) = ++n; }
static void* options(uint8_t* s) { memset(s, 0, 0x78); *(uintptr_t*)s = (uintptr_t)B + 0x825B90; s[0x14] = 1; const char* k[] = {"FEC_RED", "FEH_LOA", "FEO_DIS", "FEO_AUD", "FEO_LAN"}; for (int i = 0; i < 5; i++) item(s, k[i], acts[i]); return s; }
static void flow(void* p, bool a, bool b) { ((uint8_t*)p)[0x14] = a; ((uint8_t*)p)[0x15] = b; }
static void menuItems(uint8_t* s) { const char* k[] = {"FEP_RES", "FEP_OPT", "FEH_STA", "FEP_STG", "FEP_QUI"}; for (int i = 0; i < 5; i++) item(s, k[i], acts[i]); }
static void flowDtor(uint8_t* s) { free(*(void**)(s + 0x60)); free(s); }
static void ascii(const char* t, uint16_t* o) { while (*t) *o++ = (uint8_t)*t++; *o = 0; }
static const uint16_t* text(void* a, const char* k) { auto t = textGet(a, k); return t ? t : missing; }
static void* texture(const char*) { return tex; }
static void changed(int a, int b, void* d) { changedCalls++; lastOld = a; lastNew = b; lastData = d; }
static const char* drawn(int v, void* d) { static char b[32]; snprintf(b, 32, "%s%d km", d ? (const char*)d : "", v); return b; }
static void click(uintptr_t) { clicks++; } static void tabClick(void* d) { tabClicks += *(int*)d; }
static int addImg(const char* n, bool reg) { assert(reg); imgs.push_back(n); return (int)imgs.size(); }
static uintptr_t loadDb(const char*, bool, int) { dbLoads++; return 0x55; }
static uint8_t* pedPool; static int8_t pedFlags[4] = {-1, 3, -1, 0}; static sa::Pool peds, *pedsP = &peds;
static void command(void* t) { uint8_t* c = *(uint8_t**)((uint8_t*)t + 0x20); uint32_t* L = (uint32_t*)((uint8_t*)t + 0x6C); const int op = *(uint16_t*)c; c += 2;
    if (op == 0x009A) { int a, m; float x; assert(c[0] == 1); memcpy(&a, c + 1, 4); assert(c[5] == 1); memcpy(&m, c + 6, 4); assert(c[10] == 6); memcpy(&x, c + 11, 4); assert(a == 4 && m == 7 && x == 1.5f && c[25] == 3); L[0] = 1 << 8 | 3; }
    ((uint8_t*)t)[0x115] = op == 0x00DF; }
}
static void sauTest() {
    using namespace st;
    uint8_t* oldB = B; const size_t kSize = 0xD40000; B = (uint8_t*)calloc(1, kSize);
    const char* real = getenv("MU_GTASA"); bool haveReal = false;
    if (FILE* f = real ? fopen(real, "rb") : nullptr) { // muat segmen dan relokasi seperlunya
        fseek(f, 0, SEEK_END); std::vector<uint8_t> e(ftell(f)); rewind(f); assert(fread(e.data(), 1, e.size(), f) == e.size()); fclose(f);
        const uint64_t ph = *(uint64_t*)&e[0x20]; const int n = *(uint16_t*)&e[0x38]; uint64_t dyn = 0, dsz = 0;
        for (int i = 0; i < n; i++) { const uint8_t* p = &e[ph + i * 56]; const uint64_t off = *(uint64_t*)(p + 8), va = *(uint64_t*)(p + 16), sz = *(uint64_t*)(p + 32); if (*(uint32_t*)p == 1) { assert(va + sz < kSize); memcpy(B + va, &e[off], sz); } if (*(uint32_t*)p == 2) { dyn = va; dsz = sz; } }
        uint64_t rela = 0, relasz = 0, jmp = 0, jmpsz = 0, sym = 0; for (uint64_t o = 0; o < dsz; o += 16) { const uint64_t t = *(uint64_t*)(B + dyn + o), v = *(uint64_t*)(B + dyn + o + 8); if (t == 7) rela = v; if (t == 8) relasz = v; if (t == 23) jmp = v; if (t == 2) jmpsz = v; if (t == 6) sym = v; }
        auto apply = [&](uint64_t at, uint64_t sz) { for (uint64_t o = 0; o < sz; o += 24) { const uint64_t w = *(uint64_t*)(B + at + o), inf = *(uint64_t*)(B + at + o + 8), add = *(uint64_t*)(B + at + o + 16); const uint32_t ty = (uint32_t)inf; const uint64_t sv = *(uint64_t*)(B + sym + (inf >> 32) * 24 + 8); *(uint64_t*)(B + w) = ty == 1027 ? (uint64_t)B + add : sv ? (uint64_t)B + sv + add : 0; } };
        apply(rela, relasz); apply(jmp, jmpsz); haveReal = true;
    }
    struct { uint32_t slot, fn; void* fake; } kSlots[] = {{0x849AD0, 0x35AE0C, (void*)scr<0x825C00, true>}, {0x847120, 0x36334C, (void*)scr<0x825FE8, true>}, {0x848808, 0x363560, (void*)scr<0x8260A0, true>}, {0x83FD08, 0x363768, (void*)scr<0x826158, true>}, {0x849C00, 0x364710, (void*)scr<0x826268, false>},
        {0x846BC8, 0x366B5C, (void*)destroy}, {0x844008, 0x6CBEF0, (void*)ascii}, {0x825FA0, 0x361C3C, nullptr}, {0x83DC48, 0x66DB9C, (void*)text}, {0x846C40, 0x35A76C, (void*)options}, {0x845E50, 0x358010, (void*)menuItems},
        {0x8432F0, 0x55B648, (void*)+[](void* p) -> uintptr_t { return (uintptr_t)p; }}, {0x843A80, 0x55F544, (void*)+[](const char*) -> uintptr_t { return 1; }}, {0x8459D8, 0x36D0C8, (void*)+[] {}}, {0x848000, 0x3913F8, (void*)+[] { imgInits++; }},
        {0x8453A8, 0x39155C, (void*)addImg}, {0x846998, 0x4ED8B0, (void*)+[](uint8_t*, int) {}}, {0x8477C8, 0x286718, (void*)texture}, {0x846FE8, 0x355DFC, (void*)+[](void*) {}}, {0x83DED0, 0x523EA8, (void*)+[](float) {}}, {0x840FE8, 0x38AF9C, nullptr}, {0x84B5D0, 0x972BEC, nullptr}};
    for (auto& k : kSlots) { if (haveReal) assert(*(uint8_t**)(B + k.slot) == B + k.fn); if (k.fake) *(void**)(B + k.slot) = k.fake; }
    static Setting native[37]; native[4] = {nullptr, kOnOff, 1, 0, 0, 1, 0, 0}; static void* orgW[190]; if (haveReal) { assert(*(uint8_t**)(B + 0x851498) == B + 0x8BEB38 && *(uint8_t**)(B + 0x850910) == B + 0x8D2010); }
    *(void**)(B + 0x851498) = native; *(void**)(B + 0x850910) = orgW;
    syms["_ZN12SelectScreen7AddItemEPNS_13MenuSelectionE"] = (void*)addRow; syms["_ZN16CharSelectScreenC2EPKcb"] = (void*)charCtor; syms["_ZN10MenuScreen10PushScreenEPS_b"] = (void*)st::push; syms["_ZN22TextureDatabaseRuntime10GetTextureEPKc"] = (void*)texture; syms["GxtErrorString"] = missing;
    syms["_ZN22TextureDatabaseRuntime4LoadEPKcb21TextureDatabaseFormat"] = (void*)loadDb; syms["_ZN14CRunningScript17ProcessOneCommandEv"] = (void*)command; syms["_ZN6CPools11ms_pPedPoolE"] = &pedsP; syms["_Z13RenderEffectsv"] = (void*)+[] {}; syms["_ZN10FlowScreenC2Ebb"] = (void*)flow;
    pedPool = (uint8_t*)calloc(4, 0x9C8); peds = {pedPool, pedFlags, 4};
    s_settings = native; s_text = text; s_textMissing = missing; s_screenCtor = flow; s_shadow = nullptr; s_ask = nullptr; o_rowRender = nullptr; *(void**)(B + 0x825FA0) = (void*)RowRender_Hook; o_rowRender = [](uint8_t*, uint8_t*, V2, V2, float) {};
    for (uint32_t vt : {0x825B90u, 0x825AB0u}) { *(void**)(B + vt + 8) = (void*)flowDtor; *(void**)(B + vt + 72) = (void*)onBack; } for (uint32_t vt : kScreenVt) *(void**)(B + vt + 72) = (void*)onBack;
    for (uint32_t vt : {kSelAction, kSelSetting}) *(void**)(B + vt + 40) = (void*)+[](uint8_t* r) { return (*(const uint16_t* (**)(void*, const char*))(B + 0x83DC48))(nullptr, *(const char**)(r + 8)); };

    // ---- pendaftaran
    aml::taken = true; SautilsRegister("x"); assert(!aml::iface); aml::taken = false; // SAUtils asli lebih dulu: diam
    SautilsRegister("x"); assert(aml::iface && !strcmp(aml::info->guid, "net.rusjj.gtasa.utils") && aml::info->v[0] == 1 && aml::info->v[1] == 6 && sizeof(sa::ModInfo) == 176);
    sa::SAUtils* u = (sa::SAUtils*)aml::iface;
    // mod yang memanggil sebelum OnModPreLoad kita tidak kehilangan apa pun
    static char tag[] = "="; const int early = u->AddSliderItem(5, "Render distance", 40, 10, 90, changed, drawn, tag); assert(early == 37); u->AddOnRenderListener(0, [](void*) {}); assert(aml::hooks.empty());
    auto pre = (void (*)())dlsym(dlopen(nullptr, RTLD_NOW), "OnModPreLoad"); assert(pre); pre(); pre(); assert(aml::told.size() == 1 && aml::hooks.size() == 1 && *(void**)(B + 0x851498) == sa::s_table && sa::s_table[4].value == 1);
    if (haveReal) { assert(sa::s_oldWidgets == orgW && *(uint32_t*)(B + 0x36D12C) == 0xF11FE27F && *(uint32_t*)(B + 0x36F56C) == 0xF103FB3F && *(uint32_t*)(B + 0x36FC20) == 0x52801FD4); puts("  titik patch cocok dengan libGTASA.so asli"); }
    // ---- mod: OnModLoad
    static const char* kYN[] = {"No", "Yes"}; static int two = 2;
    const int inDisplay = u->AddClickableItem(2, "Better shadows", 0, 0, 1, kYN, changed), inLang = u->AddClickableItem(4, "Extra text", 1, 0, 1, kYN, nullptr); u->AddButton(5, "Reset mod", click);
    const uint8_t tab = u->AddSettingsTab("SkyGFX", "sky"); assert(tab == 6); const int inTab = u->AddClickableItem(tab, "Bloom", 1, 0, 1, kYN, changed, &two); u->AddSettingsTabButton("Open Folder", tabClick, 3, "x", &two); u->AddSettingsTabButton("Spawn menu", tabClick, 1, "x", &two); u->AddSettingsTabButton("News", tabClick, 0, "x", &two);
    assert(u->ValueOfSettingsItem(inTab) == 1 && u->GetSettingValuePointer(inTab) == &sa::s_table[inTab].value && u->GetLoadedGame() == 5);
    // baris di layar game: di atas Restore Defaults; teks & slider lewat jalur mods.cpp
    auto make = [&](uint32_t slot) { uint8_t* s = (uint8_t*)malloc(0x60); (*(void* (**)(uint8_t*))(B + slot))(s); return s; };
    uint8_t* d = make(0x848808); assert(Rows(d) == 3 && *(int*)(Row(d, 1) + 0x10) == inDisplay && !strcmp(*(const char**)(Row(d, 2) + 8), "MOB_RTD")); Setting* q; assert(KindOfRow(Row(d, 1), &q) == kRowToggle && !ToggleOn(q)); { char t[64]; LabelW(RowTitle(Row(d, 1)), t, 64, false); assert(!strcmp(t, "Better shadows")); }
    uint8_t* la = make(0x849C00); assert(Rows(la) == 2 && *(int*)(Row(la, 1) + 0x10) == inLang); for (uint32_t s : {0x849AD0u, 0x847120u, 0x83FD08u}) { uint8_t* x = make(s); assert(Rows(x) == 2); (*(void (**)(uint8_t*))(B + 0x846BC8))(x); free(x); }
    sa::s_table[inDisplay].value = 1; const int dead = destroyed; (*(void (**)(uint8_t*))(B + 0x846BC8))(d); assert(changedCalls == 1 && lastOld == 0 && lastNew == 1 && destroyed == dead + 1); free(d); (*(void (**)(uint8_t*))(B + 0x846BC8))(la); free(la); assert(changedCalls == 1);
    // ---- pause gabungan ModernUI: kategori dari SAUtils sendiri
    *(uint8_t**)(gm + 0x30) = nullptr; uint8_t* p = (uint8_t*)calloc(1, 0x100); *(uintptr_t*)p = (uintptr_t)B + 0x825AB0; p[0x14] = p[0x15] = 1; (*(void (**)(uint8_t*))(B + 0x845E50))(p); assert(FlowCount(p) == 6 && !strcmp(FlowKey(p, 4), "Spawn menu") && !strcmp(FlowKey(p, 5), "FEP_QUI"));
    ModRefresh(p); assert(ModCount() == 4); { char t[64]; const char* want[] = {"MODS SETTINGS", "SKYGFX", "OPEN FOLDER", "SPAWN MENU"}; for (int i = 0; i < 4; i++) { ModLabel(i, t, 64); assert(!strcmp(t, want[i])); } }
    depth = 0; auto open = [&](int k) { *(uint8_t**)(gm + 0x30) = nullptr; const bool r = ModOpen(k, p); uint8_t* s = *(uint8_t**)(gm + 0x30); *(uint8_t**)(gm + 0x30) = nullptr; assert(r == (s != nullptr)); return s; };
    ::push(p); uint8_t* m = open(0); assert(m && Rows(m) == 2 && SettingsScreenIndex(m) == 5); { char t[64]; assert(ModSliderText(Row(m, 0), m, t, 64)); assert(!strcmp(t, "=40 km")); } ((void (*)(uintptr_t, int))*(void**)(Row(m, 1) + 0x10))(0, 0); assert(clicks == 1);
    sa::s_table[early].value = 55; (*(void (**)(uint8_t*))(B + 0x846BC8))(m); free(m); assert(changedCalls == 2 && lastOld == 40 && lastNew == 55 && lastData == tag);
    uint8_t* g = open(1); assert(g && Rows(g) == 1 && !strcmp(*(const char**)(g + 0x18), "SkyGFX")); sa::s_table[inTab].value = 0; (*(void (**)(uint8_t*))(B + 0x846BC8))(g); free(g); assert(changedCalls == 3 && lastData == &two);
    assert(!open(2) && tabClicks == 2); assert(!open(3) && tabClicks == 4); // tombol: tanpa layar, data milik mod
    { uint8_t* t = (uint8_t*)calloc(1, 0x78); (*(void (**)(uint8_t*))(B + 0x845E50))(t); assert(FlowCount(t) == 6 && !strcmp(FlowKey(t, 4), "News")); FlowRun(t, 4); assert(tabClicks == 6); flowDtor(t); }
    // ---- kejadian game, IMG, skrip, pool
    u->AddOnRWInitListener([] { rwCalls++; }); uintptr_t* db = u->AddTextureDB("mydb", true); assert(db && !*db); (*(uintptr_t (**)(void*))(B + 0x8432F0))(&two); assert(rwCalls == 1 && *db == 0x55 && dbLoads == 1);
    u->AddIMG("MODS\\X.IMG"); assert(imgs.empty()); (*(void (**)())(B + 0x848000))(); assert(imgInits == 1 && imgs.size() == 1 && imgs[0] == "MODS\\X.IMG"); assert(!u->IsGameInitialised()); (*(uintptr_t (**)(const char*))(B + 0x843A80))(""); assert(u->IsGameInitialised());
    u->AddPlayerUpdateListener([](uintptr_t) { playerPre++; }, false); u->AddPlayerUpdateListener([](uintptr_t) { playerPost++; }, true); (*(void (**)(uint8_t*, int))(B + 0x846998))(nullptr, 0); (*(void (**)(uint8_t*, int))(B + 0x846998))(nullptr, 1); assert(playerPre == 1 && playerPost == 1);
    u->AddOnWidgetsCreateListener([] { widgetCalls++; }); if (sa::s_oldWidgets) { static uint8_t wd[0x100]; sa::s_newWidgets[30] = wd; (*(void (**)())(B + 0x8459D8))(); assert(widgetCalls == 1 && orgW[30] == wd && u->FindFreeWidgetId() == 190); u->ToggleWidget(wd, true); assert(u->IsWidgetEnabled(30)); u->SetWidgetPos(30, 1, 2, 3, 4); float x = 9; u->GetWidgetPos(30, &x, nullptr, nullptr, nullptr); assert(x == 0); sa::s_newWidgets[30] = nullptr; }
    int ref = 0; assert(u->CreatePed(4, 7, 1.5f, 2, 3, &ref) == pedPool + 0x9C8 && ref == (1 << 8 | 3)); assert(u->GetPoolIndex(pedPool + 0x9C8) == 1 && u->GetPoolIndex(pedPool) == -1 && u->GetPoolMember(0, 3) == pedPool + 3 * 0x9C8 && !u->GetPoolMember(0, 9) && u->GetPoolSize(0) == 4);
    static const sa::Command inCar = {0x00DF, "i"}; assert(u->ScriptCommand(&inCar, 5) == 1);
    puts("SAUtils di dalam ModernUI: lulus"); s_tabCount = 0; free(B); B = oldB;
}
