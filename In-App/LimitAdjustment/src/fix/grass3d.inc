// Pembuat rumput 3D (batch 63). Berdiri sendiri (hanya math.h/stdint.h) supaya bisa diuji di PC.
// Satu tanaman = 2-4 bidang tegak bersilang. Letaknya acak tapi tetap: benihnya dari segitiga tanahnya.
typedef struct { float x, y, z; uint8_t c[4]; float u, v; } GrVert; // 24 byte
typedef struct {
    float v[3][3];          // sudut segitiga tanah
    uint32_t seed;
    int count, model;       // banyak tanaman, bentuk 0-3
    float r, g, b, a;       // warna 0-255
    float sxy, sz, vxy, vz; // ukuran dan variasinya
    float bend, bendVar;    // condong karena angin
} GrTri;
typedef struct {
    float cam[3];
    float farD, fade;       // mulai memudar di farD, habis di farD + fade
    float wind, sway, time; // condong angin game, goyangan kecil, detik
    float dense;            // 0..1: pembatas saat tanaman terlalu banyak (yang bernomor akhir memudar)
    bool (*visible)(const float* p, float radius);
} GrView;

static inline float GrRnd(uint32_t* s) { // xorshift: 0..1
    uint32_t x = *s;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    *s = x;
    return (float)(x >> 8) * (1.0f / 16777216.0f);
}
static inline uint8_t GrByte(float f) { return f <= 0 ? 0 : f >= 255 ? 255 : (uint8_t)f; }

// bidang tiap bentuk: geser x, geser y, arah (cos, sin)
static const struct { int n; float q[4][4]; } kGrModel[4] = {
    {3, {{0, 0, 1, 0}, {0.10f, 0.06f, 0.5f, 0.866f}, {-0.08f, 0.09f, -0.5f, 0.866f}}},
    {4, {{-0.45f, -0.25f, 0.94f, 0.34f}, {0.42f, -0.30f, 0.17f, 0.985f}, {0.05f, 0.45f, -0.77f, 0.64f}, {0, 0, 0.5f, -0.866f}}},
    {2, {{0, 0, 1, 0}, {0, 0, 0, 1}}},
    {2, {{0, 0, 0.8f, 0.6f}, {0, 0, -0.6f, 0.8f}}},
};

// Menulis vertex (4 per bidang) mulai dari tanaman ke-*i; berhenti kalau tempatnya tinggal kurang dari satu tanaman.
static int GrBuild(const GrTri* t, const GrView* w, int* i, GrVert* out, int room) {
    int n = 0;
    const int planes = kGrModel[t->model & 3].n;
    const float end = w->farD + w->fade;
    for (; *i < t->count; ++*i) {
        if (n + planes * 4 > room) return n;
        const float order = ((float)*i + 0.5f) / (float)t->count;
        if (order > 1.15f * w->dense) { *i = t->count; break; }
        uint32_t s = (t->seed + (uint32_t)*i * 0x9E3779B9u) | 1;
        s ^= s >> 15; s *= 0x2C1B3C6Du; s |= 1;
        float a = GrRnd(&s), b = GrRnd(&s);
        if (a + b > 1) { a = 1 - a; b = 1 - b; }
        float p[3], d2 = 0;
        for (int k = 0; k < 3; k++) {
            p[k] = t->v[0][k] + (t->v[1][k] - t->v[0][k]) * a + (t->v[2][k] - t->v[0][k]) * b;
            const float d = p[k] - w->cam[k];
            d2 += d * d;
        }
        if (d2 > end * end || d2 < 1) continue;
        const float d = sqrtf(d2);
        float fade = d > w->farD ? (end - d) / w->fade : 1;
        if (d < 2.5f) fade *= (d - 1) / 1.5f; // tepat di depan kamera: jangan menutupi layar
        // makin jauh makin jarang (yang hilang memudar dulu)
        const float keep = (1.15f - 0.65f * fminf(d / end, 1)) * w->dense;
        fade *= fminf(fmaxf((keep - order) * 7, 0), 1);
        if (fade < 0.03f) continue;
        const float half = 0.5f * (t->sxy + t->vxy * GrRnd(&s)), h = t->sz + t->vz * GrRnd(&s);
        const float centre[3] = {p[0], p[1], p[2] + h * 0.5f};
        if (w->visible && !w->visible(centre, half * 2 + h * 0.5f)) continue;
        const float yaw = GrRnd(&s) * 6.2832f, cy = cosf(yaw), sy = sinf(yaw);
        const float lean = w->wind * t->bend * (1 + t->bendVar * GrRnd(&s));
        const float sway = w->sway * h * sinf(w->time * 1.9f + p[0] * 0.35f + p[1] * 0.27f + yaw * 0.4f);
        const float tone = 0.86f + 0.28f * GrRnd(&s);
        const uint8_t top[4] = {GrByte(t->r * tone), GrByte(t->g * tone), GrByte(t->b * tone), GrByte(t->a * fade)};
        // pangkalnya lebih gelap dan menyatu dengan tanah (gambarnya penuh sampai tepi bawah)
        const uint8_t low[4] = {(uint8_t)(top[0] * 0.8f), (uint8_t)(top[1] * 0.8f), (uint8_t)(top[2] * 0.8f), (uint8_t)(top[3] * 0.3f)};
        for (int q = 0; q < planes; q++) {
            const float* m = kGrModel[t->model & 3].q[q];
            const float ox = (m[0] * cy - m[1] * sy) * half * 2, oy = (m[0] * sy + m[1] * cy) * half * 2;
            const float dx = (m[2] * cy - m[3] * sy) * half, dy = (m[2] * sy + m[3] * cy) * half;
            const float x = p[0] + ox, y = p[1] + oy, z = p[2] - 0.04f, tx = lean + sway, ty = lean - sway * 0.5f;
            const GrVert quad[4] = {
                {x - dx, y - dy, z, {low[0], low[1], low[2], low[3]}, 0, 0.985f},
                {x + dx, y + dy, z, {low[0], low[1], low[2], low[3]}, 1, 0.985f},
                {x + dx + tx, y + dy + ty, z + h, {top[0], top[1], top[2], top[3]}, 1, 0.015f},
                {x - dx + tx, y - dy + ty, z + h, {top[0], top[1], top[2], top[3]}, 0, 0.015f},
            };
            memcpy(out + n, quad, sizeof quad);
            n += 4;
        }
    }
    return n;
}
