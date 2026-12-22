// Bentuk bulan per tanggal: kisi segitiga (strip) yang terangnya nol di dalam lingkaran bayangan bumi.
// Ukuran lingkaran = tekstur "lunar" milik game (jari-jari 0,9 dari setengah lebarnya, digambar 1,7x bulan) dan jalurnya
// sama dengan CClouds::Render: tanggal 1 di kiri, tanggal 31 di kanan, 0,7x di bawah pusat bulan.
typedef struct { float x, y, z, rhw; uint8_t r, g, b, a; float s, t; } MoonVert; // RwOpenGLVertex, 28 byte
#define MOON_ROWS 24
#define MOON_VERTS (MOON_ROWS * 14)
static float MoonLit(float x, float y, float cx) { // 0 = tertutup bayangan, 1 = terang; koordinat dalam setengah ukuran bulan
    float d = sqrtf((x - cx) * (x - cx) + (y - 0.7f) * (y - 0.7f)), v = (d - (1.53f - 0.085f)) / 0.17f;
    return v < 0 ? 0 : v > 1 ? 1 : v;
}
static int MoonMesh(MoonVert* o, int day, float sx, float sy, float w, float h, float z, float rhw, const uint8_t* col) {
    const float cx = (day / 31.0f - 0.5f) * 5.4f;
    float xs[2][6], ys[2];
    int n = 0;
    for (int row = 0; row < MOON_ROWS; row++) {
        for (int e = 0; e < 2; e++) {
            float y = ys[e] = -1.0f + 2.0f * (row + e) / MOON_ROWS, dy = (y - 0.7f) * (y - 0.7f);
            float ho = 1.615f * 1.615f - dy, hi = 1.445f * 1.445f - dy; // tepi luar & dalam lingkaran
            ho = ho > 0 ? sqrtf(ho) : 0; hi = hi > 0 ? sqrtf(hi) : 0;
            const float p[6] = {-1, cx - ho, cx - hi, cx + hi, cx + ho, 1};
            for (int i = 0; i < 6; i++) xs[e][i] = p[i] < -1 ? -1 : p[i] > 1 ? 1 : p[i];
        }
        for (int i = 0; i < 6; i++)
            for (int e = 0; e < 2; e++) {
                float x = xs[e][i], y = ys[e], k = MoonLit(x, y, cx);
                MoonVert v = {sx + x * w, sy + y * h, z, rhw, (uint8_t)(col[0] * k), (uint8_t)(col[1] * k), (uint8_t)(col[2] * k), 255,
                              (x + 1) * 0.5f, (y + 1) * 0.5f};
                if (i == 0 && e == 0) o[n++] = v; // sambungan antar baris (segitiga kosong)
                o[n++] = v;
                if (i == 5 && e == 1) o[n++] = v;
            }
    }
    return n;
}
