// ---- Game tiruan ----
static std::map<std::string, std::vector<uint16_t>> texts;
static const uint16_t* textGet(void*, const char* k) { auto i = texts.find(k); return i == texts.end() ? nullptr : i->second.data(); }
static uint8_t gm[0x100]; static int rs[20]; static uint8_t theText[16]; static int lastDev;
// status jari seperti game: 2 tekan, 3 tahan, 0 lepas, 1 diam; posisi dalam satuan menu
static void touch(int px, int py, int st) {
    gm[0x8E] = 1; lastDev = 0; *(int*)(gm + 0xB0) = st;
    ((float*)(gm + 0x90))[0] = (px - SW / 2.f) * 480.f / SH + 320; ((float*)(gm + 0x90))[1] = py * 480.f / SH;
}
static void setState(int st) { *(int*)(gm + 0xB0) = st; }
static int sounds[8]; static void sound(void*, int e, float, float) { sounds[e]++; }
static uint8_t audio[8];
static bool upP, downP; static bool up() { return upP; } static bool down() { return downP; }
static std::map<std::string, void*> syms;
void* GameSym(const char* n) { auto i = syms.find(n); return i == syms.end() ? nullptr : i->second; }
static int origRender, origUpdate, acted[8], backs; static uint8_t lastTouchFlag;
static void origR(uint8_t*) { origRender++; }
static void origU(uint8_t* s, float) { origUpdate++; lastTouchFlag = gm[0x8E]; float& a = *(float*)(s + 0x10); if (a < 1) a += 0.2f; }
static void act0() { acted[0]++; } static void act1() { acted[1]++; } static void act2() { acted[2]++; } static void act3() { acted[3]++; } static void act4() { acted[4]++; } static void act5() { acted[5]++; }
static void (*acts[])() = {act0, act1, act2, act3, act4, act5};
static uint8_t* stack[4]; static int depth;
static void push(uint8_t* s) { stack[depth++] = s; *(int*)(gm + 0x24) = depth; *(uint8_t***)(gm + 0x28) = stack; }
static void onBack(uint8_t*) { backs++; }
static void T(const char* k, const char* v) { std::vector<uint16_t> s; while (*v) s.push_back((uint8_t)*v++); s.push_back(0); texts[k] = s; }
static uint8_t* screenObj(uint32_t vt, std::vector<const char*> keys) {
    uint8_t* s = (uint8_t*)calloc(1, 0x100); *(uintptr_t*)s = (uintptr_t)B + vt; s[0x14] = 1;
    Item* it = (Item*)calloc(keys.size(), sizeof(Item)); for (size_t i = 0; i < keys.size(); i++) { it[i].key = keys[i]; it[i].action = acts[i]; }
    *(int*)(s + 0x5C) = keys.size(); *(Item**)(s + 0x60) = it; return s;
}
static void frameAt(uint32_t slot, uint8_t* s, const char* out) {
    void (*u)(uint8_t*, float) = *(void (**)(uint8_t*, float))(B + slot); u(s, 1 / 30.f);
    fb.assign(SW * SH * 3, 0);
    void (*r)(uint8_t*) = *(void (**)(uint8_t*))(B + 0x846FE8); raster = out; r(gm); raster = true;
    if (out) save(out);
}
static void frame(uint8_t* s, const char* out = nullptr) { depth = 0; push(s); frameAt(0x83E6A8, s, out); }

// ---- Layar pengaturan tiruan (SelectScreen) ----
static Setting settings[37];
static const char* kOnOff[] = {"FEM_OFF", "FEM_ON"}; static const char* kQual[] = {"FED_LOW", "FED_MED", "FED_HIG", "FED_VHI"};
static int actionRuns, applied;
static float rowLeft(uint8_t* s) { return (*(float (***)(uint8_t*))s)[12](s); }
// SelectScreen::Update yang disederhanakan, mengikuti urutan game
static void selUpdate(uint8_t* s, float dt) {
    origUpdate++;
    auto vt = *(void***)s;
    int& sel = *(int*)(s + 0x40); const int n = *(int*)(s + 0x24);
    const int st = *(int*)(gm + 0xB0); const float mx = ((float*)(gm + 0x90))[0], my = ((float*)(gm + 0x90))[1];
    if (gm[0x8E] && st != 3) {
        float y = ((float (*)(uint8_t*))vt[16])(s) + ((float (*)(uint8_t*))vt[15])(s); int hit = -1;
        const float l = rowLeft(s), r = ((float (*)(uint8_t*))vt[13])(s);
        for (int i = 0; i < n; i++) { const float h = ((float (*)(uint8_t*, int))vt[17])(s, i); if (!((bool (*)(uint8_t*))vt[20])(s) && mx >= l && mx <= r && my >= y && my <= y + h) hit = i; y += h; }
        if (hit != sel) { sel = hit; if (st == 0) setState(1); }
    }
    float& a = *(float*)(s + 0x10); a = a + 5 * dt > 1 ? 1 : a + 5 * dt;
    if (sel >= 0) { uint8_t* row = (*(uint8_t***)(s + 0x28))[sel]; (*(void (***)(uint8_t*, uint8_t*, float))row)[6](row, s, dt); }
}
static const uint16_t* rowTitle(uint8_t* r) { return *(const uint16_t**)(r + 0x40); }
static void rowInput(uint8_t* r, uint8_t*, float) {
    const int st = *(int*)(gm + 0xB0); const uintptr_t vt = *(uintptr_t*)r - (uintptr_t)B;
    if (vt == kSelAction) { if (st == 0) actionRuns++; return; }
    Setting* tb = *(Setting**)(B + 0x851498); Setting& e = (tb ? tb : settings)[*(int*)(r + 0x10)];
    if (vt == kSelRadio && st == 0) {
        const float* p = (const float*)(r + 0x88); const float mx = ((float*)(gm + 0x90))[0], my = ((float*)(gm + 0x90))[1];
        if (my <= p[3] && my >= p[1] && mx >= p[0] && mx <= p[2]) { int k = (int)((mx - p[0]) * 12 / (p[2] - p[0])) + 1; if (k != 12) e.value = k; }
        return;
    }
    if (e.type == 1) {
        const float* p = (const float*)(r + 0x18); const float f = (((float*)(gm + 0x90))[0] - p[0]) / (p[1] - p[0]);
        if (f < 1 && st == 2 && f > 0) r[0x20] = 1;
        if (r[0x20]) { if (st == 0) r[0x20] = 0; else if (st == 3) e.value = e.min + (int)(fminf(fmaxf(f, 0), 1) * (e.max - e.min)); }
        return;
    }
    if (st == 0) { e.value = e.value >= e.max ? e.min : e.value + 1; applied++; }
}
static std::vector<std::vector<uint16_t>> titles;
static uint8_t* rowObj(uint32_t vt, const char* title, int setting) {
    uint8_t* r = (uint8_t*)calloc(1, 0xA0); *(uintptr_t*)r = (uintptr_t)B + vt; *(int*)(r + 0x10) = setting;
    std::vector<uint16_t> t; for (const char* c = title; *c; c++) t.push_back((uint8_t)*c); t.push_back(0); titles.push_back(t);
    *(const uint16_t**)(r + 0x40) = titles.back().data(); return r;
}
static uint8_t* selScreen(uint32_t vt, std::vector<uint8_t*> rows) {
    uint8_t* s = (uint8_t*)calloc(1, 0x100); *(uintptr_t*)s = (uintptr_t)B + vt; s[0x14] = 1;
    uint8_t** list = (uint8_t**)calloc(rows.size(), 8); for (size_t i = 0; i < rows.size(); i++) list[i] = rows[i];
    *(int*)(s + 0x24) = rows.size(); *(uint8_t***)(s + 0x28) = list; *(int*)(s + 0x40) = -1; return s;
}
static std::vector<uint16_t> station;
static const uint16_t* stationName(void*, signed char v) { char b[32]; snprintf(b, sizeof b, "Radio Los Santos %d", v); station.assign(b, b + strlen(b) + 1); return station.data(); }
// tengah baris i dalam piksel layar
static void rowCenter(uint8_t* s, int i, float fx, int* px, int* py) {
    SLayout l = ArrangeFor(s); *px = (int)((l.rowX + l.rowW * fx) * GfxScale()); *py = (int)((l.rowTop + l.rowH * (i + 0.5f)) * GfxScale());
}
static void D2P(float x, float y, int* px, int* py) { *px = (int)(x * GfxScale()); *py = (int)(y * GfxScale()); }
