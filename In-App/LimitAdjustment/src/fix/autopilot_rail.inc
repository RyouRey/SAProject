// Mencari tempat mobil di "rel" mobil warga: garis lengkung dari ruas lama ke ruas baru, persis seperti yang dihitung
// CCarCtrl::UpdateCarOnRails. Dipisah supaya bisa diuji langsung dengan biner gamenya (tools/build/test_rail.py).
typedef struct { float x, y, z; } ApVec;
static void (*g_apCurve)(const ApVec*, const ApVec*, const ApVec*, const ApVec*, float, int, ApVec*, ApVec*); // CCurves::CalcCurvePoint
static void (*g_apModify)(char*, float);                                                                      // CAutoPilot::ModifySpeed
static const char* ApLink(const char* paths, const char* car, int at) { // 14 byte per ruas; NULL = belum dimuat
    const uint16_t id = *(const uint16_t*)(car + at);
    const size_t r = id >> 10;
    if (id == 0xFFFF || r >= 72 || !((const char* const*)(paths + 0x1008))[r]) return 0;
    const char* list = ((const char* const*)(paths + 0x1248))[r];
    return list ? list + (id & 0x3FF) * 14 : 0;
}
static bool ApNodeOk(const char* paths, const char* car, int at) {
    const uint16_t r = *(const uint16_t*)(car + at);
    return r < 72 && ((const char* const*)(paths + 0x1008))[r];
}
static void ApEnd(const char* l, const char* car, int link, int inv, int lane, ApVec* p, ApVec* d) { // titik tengah lajur dan arahnya
    const int bits = (uint8_t)l[11], to = bits & 7, fro = bits >> 3 & 7;
    const float side = to == 0 ? 0.5f - (float)fro * 0.5f : fro == 0 ? 0.5f - (float)to * 0.5f : (float)(uint8_t)l[10] / 86.4f + 0.5f;
    const float dx = (float)((int8_t)l[8] * *(const int8_t*)(car + inv)) * 0.01f, dy = (float)((int8_t)l[9] * *(const int8_t*)(car + inv)) * 0.01f;
    const float off = ((float)*(const int8_t*)(car + lane) + side) * 5.4f;
    *p = (ApVec){(float)*(const int16_t*)l / 8 + off * dy, (float)*(const int16_t*)(l + 2) / 8 - off * dx, 0};
    const uint32_t seed = *(const uint16_t*)(car + 0x30) + (*(const uint16_t*)(car + link) & 0x3FFu); // tiap mobil sedikit beda garis
    const float x = dx + (float)((int)(seed & 7) - 3) * 0.009f, y = dy + (float)((int)(seed >> 3 & 7) - 3) * 0.009f;
    const float n = 1 / __builtin_sqrtf(x * x + y * y + 1e-12f);
    *d = (ApVec){x * n, y * n, 0};
}
static float ApFind(const ApVec* p, const ApVec* q, const ApVec* dp, const ApVec* dq, float x, float y, float* at) { // titik terdekat di garisnya
    ApVec c, v;
    float best = 1e9f, step = 1.0f / 48;
    for (int i = 0; i <= 48; i++) {
        g_apCurve(p, q, dp, dq, (float)i * step, 1000, &c, &v);
        const float d = (c.x - x) * (c.x - x) + (c.y - y) * (c.y - y);
        if (d < best) { best = d; *at = (float)i * step; }
    }
    for (int k = 0; k < 10; k++) {
        step *= 0.5f;
        for (int s = -1; s <= 1; s += 2) {
            const float t = *at + (float)s * step;
            if (t < 0 || t > 1) continue;
            g_apCurve(p, q, dp, dq, t, 1000, &c, &v);
            const float d = (c.x - x) * (c.x - x) + (c.y - y) * (c.y - y);
            if (d < best) { best = d; *at = t; }
        }
    }
    return __builtin_sqrtf(best);
}
// Naik ke rel kalau moncongnya sudah di garis itu (paling jauh `near` meter) dan searah. half = setengah panjang mobil * 0,95.
// Saat memakai fisika, mobilnya masih di antara ruas "lebih lama" dan "lama" (AI sudah memikirkan satu ruas di depannya),
// sedangkan di rel antara "lama" dan "baru": catatannya digeser satu langkah.
static bool ApBoard(const char* paths, char* car, const float* m, float half, float near, int now, float* missed) {
    const char *a = ApLink(paths, car, 0x4D8), *b = ApLink(paths, car, 0x4D4);
    if (!a || !b || a == b || !ApNodeOk(paths, car, 0x4C8) || !ApNodeOk(paths, car, 0x4C0)) return false;
    ApVec p, q, dp, dq, c, e, v;
    const float x = m[12] + m[4] * half, y = m[13] + m[5] * half;
    const int lanes = (uint8_t)a[11] >> (car[0x4E4] < 0 ? 3 : 0) & 7;
    const int8_t lane = *(int8_t*)(car + 0x4E7);
    int8_t from = 0;
    float at = 0;
    *missed = 1e9f;
    ApEnd(b, car, 0x4D4, 0x4E5, 0x4E7, &q, &dq);
    for (int n = 0; n < lanes; n++) { // lajur asalnya tidak dicatat gamenya
        float t = 0;
        *(int8_t*)(car + 0x4E7) = (int8_t)n;
        ApEnd(a, car, 0x4D8, 0x4E4, 0x4E7, &p, &dp);
        const float d = ApFind(&p, &q, &dp, &dq, x, y, &t);
        if (d < *missed) { *missed = d; at = t; from = (int8_t)n; }
    }
    *(int8_t*)(car + 0x4E7) = from;
    ApEnd(a, car, 0x4D8, 0x4E4, 0x4E7, &p, &dp);
    *(int8_t*)(car + 0x4E7) = lane;
    if (*missed > near || at > 0.97f) return false;
    g_apCurve(&p, &q, &dp, &dq, at, 1000, &c, &v);
    g_apCurve(&p, &q, &dp, &dq, at + 0.03f, 1000, &e, &v);
    const float ex = e.x - c.x, ey = e.y - c.y;
    if (ex * m[4] + ey * m[5] < 0.97f * __builtin_sqrtf((ex * ex + ey * ey) * (m[4] * m[4] + m[5] * m[5]))) return false;
    *(uint32_t*)(car + 0x4C4) = *(uint32_t*)(car + 0x4C0); *(uint32_t*)(car + 0x4C0) = *(uint32_t*)(car + 0x4C8); // titik baru = lama = lebih lama
    *(uint16_t*)(car + 0x4D6) = *(uint16_t*)(car + 0x4D4); *(uint16_t*)(car + 0x4D4) = *(uint16_t*)(car + 0x4D8); // ruas
    car[0x4E6] = car[0x4E5]; car[0x4E5] = car[0x4E4];                                                           // arah ruas
    car[0x4E8] = lane; car[0x4E7] = from;                                                                       // lajur
    const float* w = (const float*)(car + 0x68);
    const float speed = (w[0] * m[4] + w[1] * m[5]) * 60;
    *(int*)(car + 0x4D0) = 1000;                        // waktu tempuh ruas ini; ModifySpeed menghitung ulang dari sini
    *(int*)(car + 0x4CC) = now - (int)(at * 1000);      // waktu masuk ruas
    g_apModify(car + 0x4C0, speed > 1 ? speed : 1);
    *(float*)(car + 0x4FC) = speed > 1 ? speed : 1;     // batas kecepatan sampai pengecekan lalu lintas berikutnya
    for (int i = 0; i < 3; i++) *(float*)(car + 0x74 + i * 4) = 0; // sisa putaran
    *(uint8_t*)(car + 0x5A) = (uint8_t)((*(uint8_t*)(car + 0x5A) & 7) | 2 << 3); // STATUS_SIMPLE
    return true;
}
