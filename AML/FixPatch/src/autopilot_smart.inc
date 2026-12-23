// Lapisan "pengemudi" di atas kemudi AI game (AP2). AI-nya tetap yang menyetir dan mengikuti jalan; lapisan ini melihat lebih
// jauh dan membatasi atau memperhalus hasilnya. AI game hanya melihat 14 m untuk mobil & orang, 12 m untuk lampu merah, dan
// satu tikungan dalam 40 m. Satuan di sini meter, detik, m/s.
enum { kSmMax = 160 };
typedef struct { float x, y, s; } SmPoint; // s = jarak dari mobil sepanjang jalannya
typedef struct {
    SmPoint p[kSmMax];
    int n;
    float len, hx, hy;        // panjang; arah jalan di tempat mobil
    float off;                // mobil bergeser berapa meter dari tengah lajur, + = kanan
    float light;              // jarak ke garis lampu yang tidak hijau, <0 = tidak ada
    bool yellow, whole;       // lampunya masih kuning; jalurnya sampai ke tujuan
    float nx, ny;             // arah ruas berikutnya, untuk pindah lajur
    int lanes;                // lajur searah di ruas berikutnya
    float ex, ey, edx, edy;   // titik ruas terakhir dan arahnya, untuk menyambung lengkungan
} SmPath;
typedef struct { float v, aim, light, corner; bool hold, red, panic, beside; float lead, leadGap, grip; const struct SmBox* by; } SmPlan; // hold = sengaja berhenti, red = karena lampu
typedef struct SmBox { float x, y, fx, fy, vx, vy, hl, hw, s, side, along, across, ahead; bool ped, dead; } SmBox; // satu kendaraan atau orang di dekat jalan kita
static bool g_apRoam;                    // g_apRoute berisi jalan-jalan acak, bukan rute ke tujuan
static void** g_smCars;       // CPools::ms_pVehiclePool
static const float* (*g_smCol)(const char*);
static uint8_t (*g_smLight1)(void);
static uint8_t (*g_smLight2)(void);
static const float* g_smWet;
static float g_smV, g_smAcc, g_smWant, g_smBias; // laju dan percepatan terukur, percepatan yang diminta, koreksi tanjakan/beban
static int g_smFrom;                    // lajur di ruas yang baru dilewati; AI hanya menyimpan dua yang di depan
static float g_smHead[4], g_smTail[4];  // titik dan arah ruas yang baru dilewati, dan yang sebelumnya: AI pindah ruas 5-8 m sebelum titiknya
static bool g_smTailOk;
static float g_smGo[2];                 // lampu yang diputuskan untuk dilewati
static uint32_t g_smGoAt;               // sudah memutuskan lewat saat kuning: jangan berubah pikiran sampai saat ini
static uint32_t g_smLaneAt, g_smSlowAt, g_smStopAt;
enum { kSmBoxes = 96 };
static SmBox g_smBox[kSmBoxes];
static int g_smBoxes;
static float g_smShift, g_smPassEnd;   // geser dari tengah lajur untuk melewati penghalang, + = kanan; sampai sejauh ini
static bool g_smPass, g_smBold;         // sedang melewati; sudah lama buntu, jadi boleh lebih mepet dan naik trotoar sedikit
static const char* g_smHold;   // sebab berhenti, untuk catatan

// ruas dari titik a ke b: datanya, arah pakainya, dan jumlah lajur searah
static const char* SmLink(const char* paths, ApNode a, ApNode b, int* inv, int* lanes) {
    const char* n = ApNodeAt(paths, a);
    for (int i = 0; n && i < ApLinks(n); i++) {
        ApNode q;
        int len;
        if (!ApNeighbour(paths, a, n, i, &q, &len)) return NULL;
        if (!ApSame(q, b)) continue;
        size_t r = a.region;
        const uint16_t* list = AP_ARR(const uint16_t, 0x1B48);
        if (!list) return NULL;
        const uint16_t at = list[*(const int16_t*)(n + 0x18) + i];
        r = at >> 10;
        if (r >= AP_REGIONS || !AP_ARR(const char, 0x1008) || !AP_ARR(const char, 0x1248)) return NULL;
        const char* l = AP_ARR(const char, 0x1248) + (at & 0x3FF) * 14;
        *inv = a.region < b.region || (a.region == b.region && a.index < b.index) ? -1 : 1;
        const int bits = (uint8_t)l[11];
        *lanes = (ApSame(*(const ApNode*)(l + 4), a) ? bits >> 3 : bits) & 7;
        return l;
    }
    return NULL;
}
static void SmLane(const char* l, int inv, int lane, float* x, float* y, float* dx, float* dy) { // tengah lajur di ruas itu
    const int bits = (uint8_t)l[11], to = bits & 7, fro = bits >> 3 & 7;
    const float side = to == 0 ? 0.5f - (float)fro * 0.5f : fro == 0 ? 0.5f - (float)to * 0.5f : (float)(uint8_t)l[10] / 86.4f + 0.5f;
    *dx = (float)((int8_t)l[8] * inv) * 0.01f;
    *dy = (float)((int8_t)l[9] * inv) * 0.01f;
    *x = (float)*(const int16_t*)l / 8 + ((float)lane + side) * 5.4f * *dy;
    *y = (float)*(const int16_t*)(l + 2) / 8 - ((float)lane + side) * 5.4f * *dx;
}
static bool SmStopLine(const char* l, ApNode into, bool* yellow) { // lampu di ujung ruas ini tidak hijau untuk kita?
    const uint32_t bits = (uint8_t)l[11] | (uint32_t)(uint8_t)l[12] << 8, cycle = bits >> 8 & 3;
    if (!cycle || cycle == 3 || ApSame(*(const ApNode*)(l + 4), into) != !!(bits & 0x40)) return false;
    const uint8_t c = cycle == 1 ? g_smLight1() : g_smLight2(); // 0 hijau, 1 kuning, 2 merah
    *yellow = c == 1;
    return c != 0;
}
static void SmAdd(SmPath* q, float x, float y) {
    if (q->n >= kSmMax) return;
    if (!q->n) { q->p[q->n++] = (SmPoint){x, y, 0}; return; }
    const SmPoint* e = &q->p[q->n - 1];
    const float d = hypotf(x - e->x, y - e->y);
    if (d < 1) return;
    q->len = e->s + d;
    q->p[q->n++] = (SmPoint){x, y, q->len};
}
static float SmCross(float ax, float ay, float adx, float ady, float bx, float by, float bdx, float bdy) { // sejauh apa garis a memotong garis b
    const float dir = adx * bdy - ady * bdx;
    return dir == 0 ? -1 : -((ax - bx) * bdy - (ay - by) * bdx) / dir;
}
// Sambung ke titik ruas berikutnya lewat lengkungan yang sama dengan mobil warga di rel (CCurves::CalcCurvePoint)
static void SmLine(SmPath* q, float x, float y, float dx, float dy) {
    const float l = fmaxf(hypotf(dx, dy), 0.01f);
    dx /= l; dy /= l;
    const float ax = q->ex, ay = q->ey, ux = q->edx, uy = q->edy;
    const bool first = !q->n;
    q->ex = x; q->ey = y; q->edx = dx; q->edy = dy;
    if (first) { SmAdd(q, x, y); return; }
    const float a = SmCross(ax, ay, ux, uy, x, y, dx, dy), b = SmCross(x, y, -dx, -dy, ax, ay, ux, uy), dot = ux * dx + uy * dy;
    if (dot > 0.9995f) { SmAdd(q, x, y); return; } // lurus
    if (a > 0 && b > 0) { // lurus, belok, lurus
        const float bend = fminf(fminf(a, b), 6), sx = ax + ux * (a - bend), sy = ay + uy * (a - bend), tx = x - dx * (b - bend), ty = y - dy * (b - bend);
        SmAdd(q, sx, sy);
        const int n = bend > 3 ? 6 : 3;
        for (int i = 1; i <= n; i++) {
            const float t = (float)i / (float)n, k = 1 - t;
            SmAdd(q, (sx + ux * t * bend) * k + (tx - dx * k * bend) * t, (sy + uy * t * bend) * k + (ty - dy * k * bend) * t);
        }
    } else { // bergeser: dua garis dilebur
        const float d = hypotf(x - ax, y - ay);
        const int n = d > 40 ? 10 : 6;
        for (int i = 1; i < n; i++) {
            const float t = (float)i / (float)n, k = 0.5f - 0.5f * cosf(t * 3.14159f);
            SmAdd(q, (ax + ux * t * d) * (1 - k) + (x - dx * (1 - t) * d) * k, (ay + uy * t * d) * (1 - k) + (y - dy * (1 - t) * d) * k);
        }
    }
    SmAdd(q, x, y);
}
static const char* SmOwn(int link, int inv, int n, float* x, float* y, float* dx, float* dy) { // ruas yang sedang dipegang AI
    const char* paths = g_apPaths;
    const uint16_t at = AP_F(uint16_t, link);
    const size_t r = at >> 10;
    if (at == 0xFFFF || r >= AP_REGIONS || !AP_ARR(const char, 0x1008) || !AP_ARR(const char, 0x1248)) return NULL;
    const char* l = AP_ARR(const char, 0x1248) + (at & 0x3FF) * 14;
    SmLane(l, AP_F(int8_t, inv), n < 0 ? 0 : n, x, y, dx, dy);
    return l;
}
// Tengah lajur di depan mobil: ruas yang baru dilewati, yang dituju AI, berikutnya, titik di daftarnya, lalu sisa rute
static void SmLook(SmPath* q, const float* m, const ApNode* more, int left, bool end) {
    memset(q, 0, sizeof *q);
    q->light = -1;
    const float f = hypotf(m[4], m[5]);
    float x, y, dx, dy, light = -1, light2 = -1;
    const ApNode* list = &AP_F(ApNode, kApList);
    const int have = AP_F(int16_t, kApCount) > 0 ? AP_F(int16_t, kApCount) : 0, lane1 = AP_F(int8_t, 0x4E8);
    ApNode a = AP_F(ApNode, kApOldNode), b = AP_F(ApNode, kApNewNode);
    if (!end && SmOwn(0x4D8, 0x4E4, g_smFrom, &x, &y, &dx, &dy) && AP_F(uint16_t, 0x4D8) != AP_F(uint16_t, kApOldLink) && hypotf(x - m[12], y - m[13]) < 150) {
        if (g_smTailOk && hypotf(g_smTail[0] - m[12], g_smTail[1] - m[13]) < 150) SmLine(q, g_smTail[0], g_smTail[1], g_smTail[2], g_smTail[3]);
        SmLine(q, x, y, dx, dy);
        g_smHead[0] = x; g_smHead[1] = y; g_smHead[2] = dx; g_smHead[3] = dy;
    }
    else SmLine(q, m[12], m[13], m[4], m[5]);
    if (end) { SmAdd(q, AP_F(float, kApTarget), AP_F(float, kApTarget + 4)); q->whole = true; }
    else {
        const char* l = SmOwn(kApOldLink, 0x4E5, AP_F(int8_t, 0x4E7), &x, &y, &dx, &dy);
        bool yellow = false;
        if (l) { SmLine(q, x, y, dx, dy); if (SmStopLine(l, a, &yellow)) { light = q->len; q->yellow = yellow; } }
        for (int i = 1; l && q->len < 170 && q->n < kSmMax - 14; i++) {
            int inv = 1, lanes = 1;
            l = SmLink(g_apPaths, a, b, &inv, &lanes);
            if (!l) break;
            const int lane = lane1 < lanes ? lane1 : lanes - 1;
            SmLane(l, inv, lane < 0 ? 0 : lane, &x, &y, &dx, &dy);
            if (i == 1) { q->lanes = lanes; q->nx = dx; q->ny = dy; }
            SmLine(q, x, y, dx, dy);
            if (light2 < 0 && SmStopLine(l, b, &yellow)) { light2 = q->len; if (light < 0) q->yellow = yellow; }
            a = b;
            if (i - 1 < have && i - 1 < 8) b = list[i - 1];
            else if (i - 1 - have < left) b = more[i - 1 - have];
            else { q->whole = true; break; }
        }
    }
    if (q->n < 2) { SmAdd(q, m[12] + m[4] / f * 60, m[13] + m[5] / f * 60); q->whole = false; }
    // mobilnya di mana pada garis itu: ruas pertama atau kedua, dipotong di sana
    int at = 1;
    float best = 1e9f, cut = 0;
    for (int i = 1; i < q->n && (i < 4 || q->p[i - 1].s < 160); i++) {
        const SmPoint *u = &q->p[i - 1], *v = &q->p[i];
        const float len = v->s - u->s, ux = (v->x - u->x) / len, uy = (v->y - u->y) / len, px = m[12] - u->x, py = m[13] - u->y;
        const float t = fminf(fmaxf(px * ux + py * uy, 0), len), d = hypotf(px - ux * t, py - uy * t);
        if (d > best - 0.5f) continue;
        best = d; at = i; cut = u->s + t; q->off = px * uy - py * ux; q->hx = ux; q->hy = uy;
    }
    const SmPoint *u = &q->p[at - 1], *v = &q->p[at];
    const float k = (cut - u->s) / (v->s - u->s);
    q->p[0] = (SmPoint){u->x + (v->x - u->x) * k, u->y + (v->y - u->y) * k, 0};
    int n = 1;
    for (int i = at; i < q->n; i++) if (q->p[i].s - cut > 0.5f) { q->p[n] = q->p[i]; q->p[n++].s -= cut; }
    if (n < 2) { q->p[1] = (SmPoint){q->p[0].x + q->hx * 10, q->p[0].y + q->hy * 10, 10}; n = 2; }
    q->n = n;
    q->len = q->p[n - 1].s;
    if (light >= 0 && light - cut > -6) q->light = light - cut;
    else if (light2 >= 0) q->light = light2 - cut;
}
static void SmAt(const SmPath* q, float s, float* x, float* y) {
    if (s <= 0) { *x = q->p[0].x + q->hx * s; *y = q->p[0].y + q->hy * s; return; }
    int i = 1, hi = q->n - 1;
    while (i < hi) { const int k = (i + hi) / 2; if (q->p[k].s < s) i = k + 1; else hi = k; }
    const SmPoint *a = &q->p[i - 1], *b = &q->p[i];
    const float t = (s - a->s) / (b->s - a->s); // lewat ujung = diteruskan lurus
    *x = a->x + (b->x - a->x) * t; *y = a->y + (b->y - a->y) * t;
}
static bool SmOn(const SmPath* q, float x, float y, float* s, float* side, float* dx, float* dy) { // posisi terhadap jalan di depan; side > 0 = kanan
    float best = 1e9f;
    for (int i = 0; i < q->n; i++) {
        float ax, ay, ux, uy, len, s0;
        if (i == 0) { ax = q->p[0].x - q->hx * 30; ay = q->p[0].y - q->hy * 30; ux = q->hx; uy = q->hy; len = 30; s0 = -30; }
        else {
            const SmPoint *a = &q->p[i - 1], *b = &q->p[i];
            len = b->s - a->s; ax = a->x; ay = a->y; ux = (b->x - ax) / len; uy = (b->y - ay) / len; s0 = a->s;
        }
        const float px = x - ax, py = y - ay, t = fminf(fmaxf(px * ux + py * uy, 0), len), ex = px - ux * t, ey = py - uy * t, d = ex * ex + ey * ey;
        if (d >= best) continue;
        best = d; *s = s0 + t; *side = px * uy - py * ux; *dx = ux; *dy = uy;
        if (fabsf(*side) * fabsf(*side) < d - 0.01f) *side = copysignf(sqrtf(d), *side); // di luar ujung ruas
    }
    return best < 40 * 40;
}
static float SmFollow(float gap, float vo, float a, float t) { // kecepatan yang masih bisa berhenti di belakang yang di depan (Gipps)
    return -a * t + sqrtf(a * a * t * t + vo * vo + 2 * a * fmaxf(gap, 0));
}
typedef struct { float hl, hw; } SmSize;
static SmSize SmBody(const char* v) {
    const float* c = g_smCol(v); // kotak batas: min lalu max
    if (!c) return (SmSize){2.4f, 1};
    return (SmSize){fminf(fmaxf(c[4], -c[1]), 12), fminf(fmaxf(c[3], -c[0]), 3)};
}
static bool SmEmpty(const char* v) { // tidak akan jalan lagi: tanpa sopir, ditinggal, atau bangkai
    const int state = (uint8_t)v[0x5A] >> 3;
    return !*(void* const*)(v + 0x5A0) || state == 4 || state == 5;
}
static void SmSee(const SmPath* q, const float* p, const float* w, SmSize b, bool ped, bool dead) {
    float dx, dy;
    SmBox o = {.x = p[12], .y = p[13], .fx = p[4], .fy = p[5], .vx = w[0] * 50, .vy = w[1] * 50, .hl = b.hl, .hw = b.hw, .ped = ped, .dead = dead};
    if (g_smBoxes >= kSmBoxes || !SmOn(q, o.x, o.y, &o.s, &o.side, &dx, &dy) || fabsf(o.side) > 25) return;
    const float c = fabsf(p[4] * dx + p[5] * dy), n = fminf(fabsf(p[4] * dy - p[5] * dx), 1);
    o.along = ped ? 0.4f : b.hl * c + b.hw * n; o.across = ped ? 0.4f : b.hl * n + b.hw * c;
    o.ahead = o.vx * dx + o.vy * dy;
    g_smBox[g_smBoxes++] = o;
}
static void SmScan(const SmPath* q, const float* m, const char* car, float far) { // semua kendaraan & orang di sekitar jalan kita
    g_smBoxes = 0;
    char** pool = (char**)*g_smCars;
    for (int i = 0, n = *(int*)((char*)pool + 0x10); i < n; i++) {
        const char* c = pool[0] + (size_t)i * 0xC68;
        if (((int8_t*)pool[1])[i] < 0 || c == car) continue;
        const float* p = LzMat(c);
        if (!p || fabsf(p[12] - m[12]) > far || fabsf(p[13] - m[13]) > far || fabsf(p[14] - m[14]) > 5) continue;
        const int type = *(const int*)(c + 0x738);
        if (type >= 3 && type <= 5 && fabsf(p[14] - m[14]) > 3) continue; // di udara atau di air
        SmSee(q, p, (const float*)(c + 0x68), SmBody(c), false, SmEmpty(c));
    }
    pool = (char**)*g_mgPool;
    for (int i = 0, n = *(int*)((char*)pool + 0x10); i < n; i++) {
        const char* c = pool[0] + (size_t)i * 0x9C8;
        if (((int8_t*)pool[1])[i] < 0 || *(const float*)(c + 0x6AC) <= 0 || ((c[0x585] & 1) && *(void* const*)(c + 0x708))) continue; // mati / di kendaraan
        const float* p = LzMat(c);
        if (!p || fabsf(p[12] - m[12]) > 45 || fabsf(p[13] - m[13]) > 45 || fabsf(p[14] - m[14]) > 3) continue;
        SmSee(q, p, (const float*)(c + 0x68), (SmSize){0.4f, 0.4f}, true, false);
    }
}
// setir menuju titik di depan pada jalur (digeser `move` ke kanan), dari posisi mana pun
static float SmAim(const SmPath* q, float s, float ahead, float move, float px, float py, float fx, float fy, float base, float* turn) {
    float x, y, bx, by;
    SmAt(q, s + ahead, &x, &y);
    SmAt(q, s + ahead - 2, &bx, &by);
    const float ux = (x - bx) / 2, uy = (y - by) / 2;
    x += uy * move - px; y -= ux * move + py;
    *turn = atan2f(fx * y - fy * x, fx * x + fy * y);
    return atanf(2 * base * sinf(*turn) / fmaxf(hypotf(x, y), 4));
}
static float SmReach(float v, bool pass) { return pass ? fmaxf(3 + v * 0.8f, 5.5f) : fminf(fmaxf(2.5f + v * 0.5f, 5), 22); }
static bool SmTouch(float x, float y, float fx, float fy, SmSize me, const SmBox* b, float bx, float by, float room) { // dua kotak miring bersentuhan?
    const float dx = bx - x, dy = by - y, c = fabsf(fx * b->fx + fy * b->fy), n = fabsf(fx * b->fy - fy * b->fx);
    if (b->ped) return fabsf(dx * fx + dy * fy) < me.hl + 0.4f + room && fabsf(dx * fy - dy * fx) < me.hw + 0.4f + room;
    return fabsf(dx * fx + dy * fy) < me.hl + b->hl * c + b->hw * n + room && fabsf(dx * fy - dy * fx) < me.hw + b->hl * n + b->hw * c + room
        && fabsf(dx * b->fx + dy * b->fy) < b->hl + me.hl * c + me.hw * n + room && fabsf(dx * b->fy - dy * b->fx) < b->hw + me.hl * n + me.hw * c + room;
}
// Jalankan mobilnya di kepala dulu: badan mobil yang sebenarnya, dari posisi dan arah sekarang. Hasil: meter sampai menyentuh sesuatu
static float SmRoll(const SmPath* q, const float* m, float s0, SmSize me, float v, float steer, bool pass, float shift, float end, float dist, const SmBox** who, float* when) {
    const SmBox* near[24];
    float room[24];
    int n = 0;
    const float f = hypotf(m[4], m[5]), base = me.hl * 1.2f, pace = fmaxf(v, 2.5f), ds = 0.6f, dt = ds / pace;
    float x = m[12], y = m[13], fx = m[4] / f, fy = m[5] / f;
    for (int i = 0; i < g_smBoxes && n < 24; i++) {
        const SmBox* b = &g_smBox[i];
        const float speed = hypotf(b->vx, b->vy), far = dist + me.hl + b->hl + speed * dist / pace;
        if (hypotf(b->x - x, b->y - y) > far) continue;
        room[n] = b->ped ? 0.5f : speed > 0.5f ? 0.4f : g_smBold ? 0.12f : 0.3f;
        while (room[n] > -0.3f && SmTouch(x, y, fx, fy, me, b, b->x, b->y, room[n])) room[n] -= 0.1f; // sudah mepet sekarang
        near[n++] = b;
    }
    *who = NULL;
    for (float s = ds; s < dist; s += ds) {
        const float t = s / pace;
        float turn, want = SmAim(q, s0 + s, SmReach(pace, pass), pass && s0 + s < end ? shift : 0, x, y, fx, fy, base, &turn);
        if (fabsf(turn) >= 1.2f) want = copysignf(0.6f, turn);
        steer += fminf(fmaxf(fminf(fmaxf(want, -0.7f), 0.7f) - steer, -2.5f * dt), 2.5f * dt);
        const float yaw = ds * tanf(steer) / base, c = cosf(yaw), z = sinf(yaw), hx = fx * c - fy * z;
        fy = fx * z + fy * c; fx = hx;
        x += fx * ds; y += fy * ds;
        for (int i = 0; i < n; i++) {
            const SmBox* b = near[i];
            const float bx = b->x + b->vx * t, by = b->y + b->vy * t;
            if (!SmTouch(x, y, fx, fy, me, b, bx, by, room[i])) continue;
            if (b->vx * b->vx + b->vy * b->vy > 1 && (t > 2.5f || (bx - x) * fx + (by - y) * fy < 0)) continue; // dia yang menabrak dari samping/belakang
            *who = b; *when = t;
            return s - ds;
        }
    }
    return 1e9f;
}
static bool SmArc(const float* m, SmSize me, float v, float steer) { // kalau setirnya ditahan begini, menyentuh sesuatu dalam 1,2 detik?
    const float f = hypotf(m[4], m[5]), base = me.hl * 1.2f, far = fminf(v * 1.2f, 12), yaw = 0.6f * tanf(steer) / base, c = cosf(yaw), z = sinf(yaw);
    float x = m[12], y = m[13], fx = m[4] / f, fy = m[5] / f;
    for (float s = 0.6f; s < far; s += 0.6f) {
        const float hx = fx * c - fy * z, t = s / fmaxf(v, 2);
        fy = fx * z + fy * c; fx = hx;
        x += fx * 0.6f; y += fy * 0.6f;
        for (int i = 0; i < g_smBoxes; i++) {
            const SmBox* b = &g_smBox[i];
            const float bx = b->x + b->vx * t, by = b->y + b->vy * t;
            if ((bx - x) * fx + (by - y) * fy > 0 && SmTouch(x, y, fx, fy, me, b, bx, by, 0.6f)) return true;
        }
    }
    return false;
}
static float SmMine(const SmPath* q, float s, float v) { // letak mobil kita di lajur saat sampai di s: sekarang -> geseran yang dituju
    const float want = g_smPass && s < g_smPassEnd ? g_smShift : 0, far = fmaxf(s, 0) * fmaxf(s, 0) * fminf(0.08f, 0.7f / fmaxf(v * v, 1));
    return q->off + fminf(fmaxf(want - q->off, -far), far); // sejauh yang bisa dibelokkan dalam jarak itu
}
// Satu benda di depan: batasi kecepatan kalau menghalangi, sekarang atau saat kita sampai
static void SmMeet(SmPlan* o, const SmPath* q, const SmBox* b, SmSize me, float v, float grip) {
    const float speed = hypotf(b->vx, b->vy), a = 7 * grip, gap0 = b->s - b->along - me.hl;
    if (b->s <= 0 || gap0 < -1.2f) return; // di belakang atau di samping
    const float spare = b->ped ? 0.35f : 0.25f;
    for (int k = 0; k <= (b->ped ? (speed > 0.6f && fabsf(b->side) < 5 ? 2 : 0) : speed > 1 ? 5 : 0); k++) {
        const float t = (float)k * 0.5f;
        float s = b->s, side = b->side, ahead = b->ahead, dx, dy;
        if (k) {
            if (!SmOn(q, b->x + b->vx * t, b->y + b->vy * t, &s, &side, &dx, &dy)) continue;
            ahead = b->vx * dx + b->vy * dy;
        }
        const float gap = s - b->along - me.hl, room = me.hw + b->across + spare - fabsf(side - SmMine(q, s - b->along, v));
        if (room <= 0 || s <= 0) continue;
        if (!k && speed < 1 && gap < 10) continue; // sedekat ini dihitung dengan badan mobil yang sebenarnya (SmRoll)
        if (k) { // akan memotong jalan kita pada saat yang sama?
            if (ahead > speed * 0.8f) break;                                    // searah: sudah dihitung dari posisinya sekarang
            if (ahead < -speed * 0.8f && !b->ped && !g_smPass) continue;        // lawan arah
            if (gap < 0 || fabsf(gap / fmaxf(v, 3) - t) > 1.1f) continue;
            if (v * v > 2 * 14 * grip * (gap + 1)) continue;                     // sudah terlalu dekat untuk berhenti: lewat saja
        }
        const float vo = k ? 0 : fmaxf(ahead, 0);
        const bool still = b->dead || (b->ped && speed < 0.4f); // beri ruang untuk berbelok melewatinya
        const float safe = fmaxf(SmFollow(gap - (still ? 6.0f : b->ped ? 3.0f : 2.5f), vo, a, 0.5f), g_smPass && still && gap > 1 ? 1.5f : 0);
        if (k == 0 && v * v - vo * vo > 2 * 14 * grip * fmaxf(gap - 0.8f, 0.2f) && v > vo + 0.5f) o->panic = true;
        if (safe < o->v) {
            o->v = safe; o->aim = gap; o->by = b;
            if (safe < 1) { o->hold = true; g_smHold = b->ped ? "orang" : k ? "memberi jalan" : "kendaraan"; }
        }
        if (!k && !b->ped && gap < o->leadGap) { o->leadGap = gap; o->lead = vo; }
        return;
    }
}
static void SmAvoid(SmPlan* o, const SmPath* q, const float* m, SmSize me, float v, float grip, bool pass) {
    const SmBox* b;
    float t = 0;
    const float d = SmRoll(q, m, 0, me, v, AP_F(float, kApSteer), pass, g_smShift, g_smPassEnd, fmaxf(v * 2.5f, 14), &b, &t);
    if (!b) return;
    const float speed = hypotf(b->vx, b->vy), f = hypotf(m[4], m[5]), ahead = (b->vx * m[4] + b->vy * m[5]) / f, vo = ahead > speed * 0.7f ? ahead : 0;
    const bool still = b->dead || (b->ped && speed < 0.4f);
    const float gap = d - vo * t, safe = fmaxf(SmFollow(gap - (pass ? 1 : still ? 5 : 2.2f), vo, 7 * grip, 0.5f), pass && speed < 0.4f && gap > 1.5f ? 1.5f : 0);
    if (v * v - vo * vo > 2 * 14 * grip * fmaxf(gap, 0.2f) && v > vo + 0.5f) o->panic = true;
    if (safe >= o->v) return;
    o->v = safe; o->aim = gap; o->by = b;
    if (safe < 1) { o->hold = true; g_smHold = b->ped ? "orang" : speed > 1 ? "memberi jalan" : "kendaraan"; }
}
static bool SmLaneFree(const SmPath* q, float shift, float v, SmSize me) { // lajur sebelah kosong, juga dari belakang
    (void)q;
    for (int i = 0; i < g_smBoxes; i++) {
        const SmBox* b = &g_smBox[i];
        if (fabsf(b->side - shift) > me.hw + b->across + 0.8f) continue;
        const float edge = me.hl + b->along;
        if (b->s > 0 ? b->s - edge < 8 + fmaxf(v - b->ahead, 0) * 2.5f : -b->s - edge < 5 + fmaxf(b->ahead - v, 0) * 3) return false;
    }
    return true;
}
// Melewati yang tidak bergerak (mobil ditinggal, orang berdiri): geser secukupnya ke sisi yang kosong, lalu kembali
static bool SmGap(const SmPath* q, float shift, float from, float to, float v, SmSize me) {
    const float pace = fmaxf(fminf(v, 6), 3);
    for (int i = 0; i < g_smBoxes; i++) {
        const SmBox* b = &g_smBox[i];
        if (fabsf(b->side - shift) > me.hw + b->across + (b->ped ? 0.6f : g_smBold ? 0.15f : 0.4f)) continue;
        const float front = b->s + b->along + me.hl, back = b->s - b->along - me.hl;
        if (b->ahead < -1) { if (back > 0 && back < to + (to / pace + 1.5f) * -b->ahead) return false; continue; } // lawan arah: harus sempat
        if (b->ahead > 1 && !b->ped && back > from) continue; // searah dan jalan terus
        if (front > (fabsf(q->off - shift) < 0.8f ? 0 : from - 4) && back < to) return false;
    }
    return true;
}
static void SmPassBy(const SmPath* q, SmPlan* o, const float* m, float v, SmSize me, uint32_t now) {
    const bool red = q->light >= 0 && q->light < 60;
    if (o->hold && v < 1 && !o->red) { if (!g_smStopAt) g_smStopAt = now; } else if (v > 2) g_smStopAt = 0;
    const uint32_t wait = g_smStopAt ? now - g_smStopAt : 0;
    if (wait > 18000) g_smBold = true; else if (!g_smStopAt && !g_smPass) g_smBold = false;
    const SmBox* top = NULL; // penghalang pertama yang memang perlu dilewati
    for (int i = 0; i < g_smBoxes; i++) {
        const SmBox* b = &g_smBox[i];
        const float gap = b->s - b->along - me.hl;
        if (gap < -1.2f || gap > 40 || fabsf(b->side - (g_smPass ? 0 : q->off)) > me.hw + b->across + 0.4f || hypotf(b->vx, b->vy) > 0.4f) continue;
        const bool queue = red && !b->ped && b->s < q->light + 6 && b->along > b->hl * 0.8f; // searah di depan lampu merah: memang antre
        if (!(b->dead || (b->ped ? wait > 2500 : wait > (queue ? 60000u : 8000u)))) continue;
        if (!top || b->s < top->s) top = b;
    }
    if (g_smPass) { // teruskan sampai penghalangnya lewat
        bool beside = false;
        for (int i = 0; i < g_smBoxes; i++) {
            const SmBox* b = &g_smBox[i];
            if (b->s + b->along + me.hl > -1 && b->s - b->along < me.hl + 6 && fabsf(b->side) < me.hw + b->across + 0.3f && hypotf(b->vx, b->vy) < 0.4f) beside = true;
        }
        if (!top && !beside) { // yang dilewati ternyata jalan lagi: jangan kembali ke lajur selama ada mobil di samping
            for (int i = 0; i < g_smBoxes; i++) {
                const SmBox* b = &g_smBox[i];
                if (b->ped || b->ahead < -1 || fabsf(b->s) > me.hl + b->along + 1.5f || fabsf(b->side) > me.hw + b->across + 0.3f) continue;
                g_smPassEnd = b->s + b->along + me.hl + 3;
                o->beside = true; // biarkan dia duluan
                return;
            }
            g_smPass = false;
            return;
        }
        if (!top) return;
        if (SmGap(q, g_smShift, 0, top->s + top->along + me.hl + 3, v, me)) { g_smPassEnd = top->s + top->along + me.hl + 2; return; }
        if (fabsf(q->off - g_smShift) < 1.2f && top->s - top->along < me.hl + 2) return; // sudah di sampingnya: jangan dibatalkan
    }
    if (!top) { g_smPass = false; return; }
    const float from = fmaxf(top->s - top->along - me.hl, 0);
    float to = top->s + top->along + me.hl + 5;
    for (int more = 1; more && to < 45;) { // di belakangnya ada lagi yang berhenti: lewati sekalian
        more = 0;
        for (int i = 0; i < g_smBoxes; i++) {
            const SmBox* b = &g_smBox[i];
            const float back = b->s - b->along - me.hl, front = b->s + b->along + me.hl + 5;
            if (back < to + 2 && front > to && back > from && fabsf(b->side) < me.hw + b->across + 0.3f && hypotf(b->vx, b->vy) < 0.4f) { to = front; more = 1; }
        }
    }
    static uint32_t tried; // mencari celah cukup 5 kali sedetik
    if (!g_smPass && now - tried < 200) return;
    tried = now;
    for (int i = 1; i <= 12; i++) for (int k = -1; k <= 1; k += 2) { // kiri dulu, setapak demi setapak
        const float shift = (float)(i * k) * 0.5f;
        const SmBox* hit;
        float when;
        if (shift > (g_smBold ? 5.5f : 3.2f) || !SmGap(q, shift, from, to, v, me)) continue; // terlalu ke kanan = trotoar
        if (SmRoll(q, m, 0, me, fminf(v, 5), AP_F(float, kApSteer), true, shift, to - 3, to + 4, &hit, &when) < 1e8f) continue; // badannya tidak muat
        if (!g_smPass) LOGI("AP2 melewati penghalang, geser %.1f m", shift);
        g_smPass = true; g_smShift = shift; g_smPassEnd = to - 3;
        return;
    }
    g_smPass = false;
}
static float SmTurn(const SmPath* q, float upto) { // belokan tajam pertama dalam jarak itu, rad; + = kiri
    for (int i = 1; i + 1 < q->n && q->p[i].s < upto; i++) {
        const SmPoint *a = &q->p[i - 1], *b = &q->p[i], *c = &q->p[i + 1];
        const float ux = b->x - a->x, uy = b->y - a->y, wx = c->x - b->x, wy = c->y - b->y, t = atan2f(ux * wy - uy * wx, ux * wx + uy * wy);
        if (fabsf(t) > 0.6f) return t;
    }
    return 0;
}
static float SmCorner(const SmPath* q, float side, float brake) { // kecepatan sekarang supaya semua tikungan di depan terlewati
    float best = 99;
    for (float s = 0; s < q->len - 3 && s < 120; s += 2.5f) {
        float x[3], y[3];
        for (int k = 0; k < 3; k++) SmAt(q, s + (float)(k - 1) * 5, &x[k], &y[k]);
        const float a = hypotf(x[1] - x[0], y[1] - y[0]), b = hypotf(x[2] - x[1], y[2] - y[1]), c = hypotf(x[2] - x[0], y[2] - y[0]);
        const float area = fabsf((x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])) * 0.5f;
        if (area < 0.12f) continue; // hampir lurus
        const float v2 = side * a * b * c / (4 * area); // jari-jari lingkaran lewat tiga titik
        best = fminf(best, sqrtf(fmaxf(v2, 9) + 2 * brake * fmaxf(s - 2, 0)));
    }
    return best;
}
// Batas kecepatan jalannya sendiri, m/s: gang, jalan kota, jalan tol
static float SmRoad(int8_t road, int lanes, bool straight, float wet) {
    const float v = road < 0 ? 7 : road == 0 ? 10 : road == 2 ? 30 : lanes >= 2 && straight ? 18 : 15;
    return v * (1 - 0.2f * wet);
}
static float SmMove(float from, float to, float up, float down) { return to > from ? fminf(from + up, to) : fmaxf(from - down, to); }

// Dipanggil sebelum AI: rencana untuk frame ini
static void SmThink(SmPlan* o, SmPath* q, const float* m, char* car, const ApNode* more, int left, bool end) {
    const float* w = (const float*)(car + 0x68);
    const float v = fmaxf((w[0] * m[4] + w[1] * m[5]) * 50, 0), wet = fminf(fmaxf(*g_smWet, 0), 1), grip = 1 - 0.3f * wet;
    const bool heavy = *(float*)(car + 0xB0) > 4500;
    const SmSize me = SmBody(car);
    const float brake = (heavy ? 4.5f : 6) * grip;
    SmLook(q, m, more, left, end);
    memset(o, 0, sizeof *o);
    o->leadGap = 1e9f; o->aim = 1e9f; o->light = -1; o->grip = grip;
    g_smHold = NULL;
    const float turn = SmTurn(q, 90);
    const float road = SmRoad(AP_F(int8_t, kApRoad), q->lanes, turn == 0, wet);
    o->corner = SmCorner(q, (heavy ? 5.5f : 9) * grip, brake);
    o->v = fminf(road, o->corner);
    if (q->whole && !g_apRoam) o->v = fminf(o->v, sqrtf(2 * 4 * fmaxf(q->len - 8, 0)) + 2); // tujuan di ujung jalan

    if (q->light >= 0) { // berhenti sekitar 8 m sebelum titik ruasnya, di garis yang juga dipakai AI
        const float d = q->light - 8;
        float lx, ly;
        SmAt(q, q->light, &lx, &ly);
        if (q->yellow && d > -6 && v * v > 2 * 10 * grip * fmaxf(d - v * 0.15f, 0.1f)) { g_smGoAt = *g_qkMs + 3000; g_smGo[0] = lx; g_smGo[1] = ly; } // kuning dan sudah tidak sempat = lewat
        if (d > -6 && !(*g_qkMs < g_smGoAt && hypotf(lx - g_smGo[0], ly - g_smGo[1]) < 9)) {
            o->light = d;
            const float s = sqrtf(2 * brake * fmaxf(d, 0));
            if (s < o->v) { o->v = s; o->aim = d; }
            if (s < 1.5f) { o->hold = o->red = true; g_smHold = "lampu"; }
        }
    }
    const uint32_t now = *g_qkMs;
    SmScan(q, m, car, fminf(20 + v * 3.5f, 110));
    {
        SmPlan probe = *o; // apa jadinya tanpa bergeser?
        for (int i = 0; i < g_smBoxes; i++) SmMeet(&probe, q, &g_smBox[i], me, v, grip);
        SmAvoid(&probe, q, m, me, v, grip, false);
        SmPassBy(q, &probe, m, v, me, now);
        if (g_smPass) o->v = fminf(o->v, probe.beside ? 2 : g_smBold ? 3 : 6);
    }
    for (int i = 0; i < g_smBoxes; i++) SmMeet(o, q, &g_smBox[i], me, v, grip);
    SmAvoid(o, q, m, me, v, grip, g_smPass);
    if (o->v < 0) o->v = 0;

    // pindah lajur lewat bidang lajur milik AI: ambil ancang-ancang untuk belok, atau mendahului yang lambat
    int8_t* lane = &AP_F(int8_t, 0x4E8);
    if (o->lead < road * 0.7f && o->leadGap < 45 && o->light < 0) { if (!g_smSlowAt) g_smSlowAt = now; } else g_smSlowAt = 0;
    if (q->lanes > 1 && !g_smPass && !end && now >= g_smLaneAt && v > 2) {
        int to = -1;
        if (turn < 0) to = *lane + 1;                      // belok kanan: lajur paling luar
        else if (turn > 0) to = *lane - 1;                 // belok kiri: lajur paling dalam
        else if (g_smSlowAt && now - g_smSlowAt > 1500) to = *lane > 0 && SmLaneFree(q, -5.4f, v, me) ? *lane - 1 : *lane + 1;
        if (to >= 0 && to < q->lanes && SmLaneFree(q, (float)(to - *lane) * 5.4f, v, me)) {
            LOGI("AP2 pindah lajur %d -> %d (%s)", *lane, to, turn != 0 ? "mau belok" : "mendahului");
            *lane = (int8_t)to;
            g_smLaneAt = now + (turn != 0 ? 2500 : 5000);
            g_smSlowAt = 0;
        }
    }
    AP_F(uint8_t, kApSpeed) = (uint8_t)(road * 1.2f + 3); // AI boleh sampai batas jalannya; pedalnya dijaga SmDrive
    AP_F(float, kApMult) = 1;
}
static float SmPush(const char* car, float need, bool panic, float wet, float* brake) { // percepatan (m/s2) -> pedal, menurut data handling kendaraannya
    const char* h = *(const char* const*)(car + 0x4A8);
    const bool bike = *(const int*)(car + 0x738) == 9;
    const float eng = fmaxf(*(const float*)(h + 0x7C) * 2000 * 2.2f, 3), full = fmaxf(*(const float*)(h + 0x94) * 2500 * (bike ? 2 : 4), 6);
    const float hold = fminf(*(const float*)(h + 0x28) * 45 * (1 - 0.25f * wet) * 0.75f / full, 1); // lebih dari ini rodanya terkunci
    *brake = need < -0.6f ? fminf(-need / full, panic ? hold : fminf(hold, 0.7f)) : 0;
    return need > 0 ? fminf(need / eng, 1) : 0;
}
// AI baru melewati satu titik ruas: catat lajur asalnya, dan batalkan pindah lajur acaknya (pindah lajur diatur SmThink)
static void SmPassed(int from) {
    g_smFrom = from;
    memcpy(g_smTail, g_smHead, sizeof g_smTail);
    g_smTailOk = g_smHead[2] != 0 || g_smHead[3] != 0;
    int inv, lanes = 0;
    if (!SmLink(g_apPaths, AP_F(ApNode, kApOldNode), AP_F(ApNode, kApNewNode), &inv, &lanes) || lanes < 1) return;
    const int lane = AP_F(int8_t, 0x4E7);
    AP_F(int8_t, 0x4E8) = (int8_t)(lane < 0 ? 0 : lane < lanes ? lane : lanes - 1);
}
// Dipanggil sesudah AI: setirnya dibawa ke garis lengkung jalan, pedalnya menurut rencana
static void SmDrive(const SmPlan* o, const SmPath* q, const float* m, char* car, bool passive, bool stop) {
    const float dt = fminf(fmaxf(*g_sbStep / 50, 0.004f), 0.1f), *w = (const float*)(car + 0x68);
    const float fwd = (w[0] * m[4] + w[1] * m[5]) * 50, v = fmaxf(fwd, 0);
    float *steer = &AP_F(float, kApSteer), *gas = &AP_F(float, kApGas), *brake = &AP_F(float, kApBrake);
    g_smAcc += (fminf(fmaxf((fwd - g_smV) / dt, -40), 40) - g_smAcc) * fminf(dt * 12, 1);
    g_smV = fwd;
    if (passive) { // sedang mundur: pelan saja; menunggu jalur: AI sepenuhnya
        g_smWant = g_smBias = 0;
        if (AP_F(int8_t, kApAct)) { *gas = fwd < -2.5f ? 0 : fwd > 0.5f ? 0 : -0.3f; *brake = fwd > 0.5f ? 0.2f : fwd < -3.2f ? 0.1f : 0; }
        return;
    }
    const SmSize me = SmBody(car);
    const float base = me.hl * 1.2f;

    // setir: AI mengarah ke satu titik ruas; ini ke titik dekat di garis lengkungnya, seperti mobil warga di rel
    {
        float turn;
        const float aim = SmAim(q, 0, SmReach(v, g_smPass), g_smPass ? g_smShift : 0, m[12], m[13], m[4], m[5], base, &turn);
        *steer += ((fabsf(turn) < 1.4f ? aim : copysignf(0.6f, turn)) - *steer) * 0.95f;
    }
    // jangan menyetir ke arah kendaraan yang tepat di samping
    for (int i = 0; i < g_smBoxes && v > 0.5f; i++) {
        const SmBox* b = &g_smBox[i];
        const float x = b->x - m[12], y = b->y - m[13], along = x * m[4] + y * m[5], right = x * m[5] - y * m[4]; // kerangka mobil kita
        if (b->ped || fabsf(along) > me.hl + b->along || fabsf(right) < 0.5f) continue;
        const float room = fabsf(right) - me.hw - b->across, keep = fminf(fmaxf(room - 0.3f, 0) * 0.35f, 1);
        if (right > 0) *steer = fmaxf(*steer, -keep); else *steer = fminf(*steer, keep);
    }
    const float slide = v > 8 ? atan2f(w[1] * m[4] - w[0] * m[5], w[0] * m[4] + w[1] * m[5]) : 0; // arah gerak dibanding moncong
    const float most = base * 16 * o->grip / fmaxf(v * v, 25) + 0.03f;                                  // lebih dari ini hanya membuat selip
    *steer = fminf(fmaxf(*steer, -most), most);
    if (fabsf(slide) > 0.12f && fabsf(slide) < 1) *steer += slide * 0.6f; // selip: setir dibalas ke arah gerak

    // pedal: percepatan yang nyaman menuju kecepatan rencana, dikoreksi dengan yang benar-benar terjadi (tanjakan, muatan)
    const bool heavy = *(float*)(car + 0xB0) > 4500;
    float want = fminf(fmaxf((o->v - fwd) * 2, o->panic ? -22 : -8), heavy ? 3 : 4.5f);
    if (stop && !(*g_qkMs < g_smGoAt)) want = fminf(want, fmaxf(-v * 4, -10)); // AI berhenti karena lampu atau jembatan
    if (o->hold && !o->red && v > 0.3f) want = fminf(want, -fminf(fmaxf(v * v / (2 * fmaxf(o->aim - 1, 0.3f)), 3), 20)); // habis tepat sebelum bendanya
    if (o->light > -6 && o->light != -1) { const float need = v * v / (2 * fmaxf(o->light - 0.5f, 0.4f)); if (need > 5) want = fminf(want, -fminf(need, 12)); } // baru berubah kuning
    if (o->panic) g_smWant = want; else g_smWant = SmMove(g_smWant, want, 9 * dt, 25 * dt);
    const bool halt = o->v < 0.3f && v < 0.5f;
    if (halt) { *gas = 0; *brake = fmaxf(SmMove(*brake, 0.3f, 1, 1), 0.3f); g_smWant = 0; g_smBias *= 1 - fminf(dt, 1); return; }
    g_smBias = fminf(fmaxf(g_smBias + (g_smWant - g_smAcc) * 1.2f * dt, -12), 12);
    if (fabsf(slide) > 0.12f && want > 0) g_smWant = fminf(g_smWant, 0.5f);
    *gas = SmPush(car, g_smWant + g_smBias, o->panic, 1 - o->grip, brake);
}
// Titik-titik untuk berkeliling, supaya AI dan lapisan ini tahu jalan jauh ke depan: aturannya sama dengan pilihan acak AI
static bool SmWalk(const char* paths, ApNode from, ApNode at, float hx, float hy, ApNode* out) {
    const char* n = ApNodeAt(paths, at);
    if (!n) return false;
    for (int ease = 0; ease < 3; ease++) { // 0 = jalan biasa, 1 = juga jalan buntu/mati, 2 = putar balik
        float total = 0;
        for (int i = 0; i < ApLinks(n); i++) {
            ApNode c;
            int len, inv, lanes;
            if (!ApNeighbour(paths, at, n, i, &c, &len)) return false;
            const char* t = ApNodeAt(paths, c);
            if (!t || ApWater(t) || ApParking(t) || (ease < 2) == ApSame(c, from)) continue;
            if (!ease && ((t[0x20] & 0x30) || (t[0x21] & 4))) continue;
            if (!SmLink(paths, at, c, &inv, &lanes) || (!lanes && ease < 2)) continue;
            const float x = ApNodeX(t) - ApNodeX(n), y = ApNodeY(t) - ApNodeY(n), l = fmaxf(hypotf(x, y), 0.1f), straight = (x * hx + y * hy) / l;
            const float w = (straight > 0.8f ? 2.5f : straight > -0.3f ? 1 : 0.1f) * (float)(1 + ((uint8_t)t[0x21] >> 4 & 3));
            total += w;
            if ((float)(rand() % 10000) < w / total * 10000) *out = c;
        }
        if (total > 0) return true;
    }
    return false;
}
// Mundur ke mana? Dicoba di kepala: lurus, kiri, kanan; dipilih yang belakangnya kosong dan sesudahnya paling leluasa maju. 0 = tidak bisa
static int8_t SmBack(const SmPath* q, const float* m, const char* car, float steer, bool look) {
    static const int8_t act[] = {22, 13, 14}; // tindakan sementara AI: mundur, mundur ke kiri, mundur ke kanan
    const SmSize me = SmBody(car);
    const float f = hypotf(m[4], m[5]), base = me.hl * 1.2f;
    float best = 0;
    int8_t pick = 0;
    for (int k = 0; k < (look ? 3 : 1); k++) {
        const float st = look ? (k == 0 ? 0 : k == 1 ? 0.65f : -0.65f) : steer;
        float p[16] = {0}, gone = 0;
        p[12] = m[12]; p[13] = m[13]; p[4] = m[4] / f; p[5] = m[5] / f;
        for (bool hit = false; gone < (look ? 4.5f : 1.5f); gone += 0.5f) {
            const float yaw = -0.5f * tanf(st) / base, c = cosf(yaw), z = sinf(yaw), hx = p[4] * c - p[5] * z, fy = p[4] * z + p[5] * c;
            const float x = p[12] - hx * 0.5f, y = p[13] - fy * 0.5f;
            for (int i = 0; i < g_smBoxes && !hit; i++) {
                const SmBox* b = &g_smBox[i];
                const float t = gone / 2.5f, bx = b->x + b->vx * t, by = b->y + b->vy * t;
                hit = (bx - x) * hx + (by - y) * fy < 0 && SmTouch(x, y, hx, fy, me, b, bx, by, 0.3f);
            }
            if (hit) break;
            p[4] = hx; p[5] = fy; p[12] = x; p[13] = y;
        }
        if (gone < 1.5f) continue;
        if (!look) return 1;
        for (int i = -12; i <= 6; i++) { // dari sana, ke sisi mana pun
            const SmBox* who;
            float when, d = fminf(SmRoll(q, p, -gone, me, 3, 0, true, (float)i * 0.5f, 14, 18, &who, &when), 18);
            d += gone * 0.3f - fabsf((float)i) * 0.1f;
            if (d > best) { best = d; pick = act[k]; }
        }
    }
    return pick;
}
static void SmNote(const float* m, const char* car, uint32_t now, const SmPlan* o, const SmPath* q) { // jejak di log, untuk dibandingkan dengan yang terlihat di layar
    static uint32_t last;
    static int lines;
    if (now - last < 2000 || lines > 900) return;
    last = now; lines++;
    LOGI("AP2 %.0f %.0f laju %.1f rencana %.1f geser %.1f setir %.2f gas %.2f rem %.2f lampu %.0f lajur %d/%d %s%s%s", m[12], m[13], g_smV, o->v, q->off, *(const float*)(car + kApSteer),
         *(const float*)(car + kApGas), *(const float*)(car + kApBrake), o->light, *(const int8_t*)(car + 0x4E8), q->lanes, g_smHold ? g_smHold : "jalan", g_smPass ? " melewati" : "", g_apAct ? " mundur" : "");
}
