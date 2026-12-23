// Rute mobil dari satu titik jalan ke titik lain, lewat data jalur game (CPathFind).
// CPathFind::DoPathSearch berhenti setelah 4950 titik (sekitar 1,5 km), jadi tidak bisa untuk seberang peta.
enum { AP_REGIONS = 64, AP_NONE = -1 };
typedef struct { uint16_t region, index; } ApNode; // CNodeAddress
#define AP_ARR(type, off) (*(type* const*)(paths + (off) + (size_t)r * 8))
static bool ApSame(ApNode a, ApNode b) { return a.region == b.region && a.index == b.index; }
static const char* ApNodeAt(const char* paths, ApNode n) {
    const size_t r = n.region;
    if (r >= AP_REGIONS) return NULL;
    const char* list = AP_ARR(const char, 0x1008);
    return list && n.index < *(const int*)(paths + 0x20E8 + r * 4) ? list + n.index * 0x28 : NULL; // titik mobil ada di depan
}
static float ApNodeX(const char* n) { return (float)*(const int16_t*)(n + 0x10) / 8; }
static float ApNodeY(const char* n) { return (float)*(const int16_t*)(n + 0x12) / 8; }
static bool ApWater(const char* n) { return n[0x20] & 0x80; }
static bool ApParking(const char* n) { const int s = (uint8_t)n[0x22] >> 4; return s == 1 || s == 2; }
static int ApLinks(const char* n) { return n[0x20] & 15; }
static bool ApNeighbour(const char* paths, ApNode at, const char* n, int i, ApNode* to, int* len) {
    const size_t r = at.region;
    const ApNode* adj = AP_ARR(const ApNode, 0x1488);
    const uint8_t* dist = AP_ARR(const uint8_t, 0x16C8);
    if (!adj || !dist) return false;
    const int slot = *(const int16_t*)(n + 0x18) + i;
    *to = adj[slot];
    *len = dist[slot];
    return true;
}
// boleh dilalui dari 'from' ke 'at'? (slot = sambungan milik 'at')
static bool ApOneWayOk(const char* paths, ApNode at, const char* n, int i, ApNode from) {
    size_t r = at.region;
    const uint16_t* links = AP_ARR(const uint16_t, 0x1B48);
    if (!links) return true;
    const uint16_t a = links[*(const int16_t*)(n + 0x18) + i];
    r = a >> 10;
    if (r >= AP_REGIONS || !AP_ARR(const char, 0x1008)) return true;
    const char* l = AP_ARR(const char, 0x1248);
    if (!l) return true;
    l += (a & 0x3FF) * 14;
    const int lanes = (uint8_t)l[11];
    return (ApSame(*(const ApNode*)(l + 4), from) ? lanes >> 3 : lanes) & 7;
}
static ApNode ApNearest(const char* paths, float x, float y) { // titik jalan terdekat, bukan air, tempat parkir, atau jalan mati
    ApNode best = {0xFFFF, 0};
    float top = 1e12f;
    for (int r = 0; r < AP_REGIONS; r++) {
        const char* n = AP_ARR(const char, 0x1008);
        const int count = n ? *(const int*)(paths + 0x20E8 + (size_t)r * 4) : 0;
        for (int i = 0; i < count; i++, n += 0x28) {
            if (ApWater(n) || ApParking(n) || n[0x20] & 0x20) continue;
            const float dx = ApNodeX(n) - x, dy = ApNodeY(n) - y, d = dx * dx + dy * dy;
            if (d < top) { top = d; best = (ApNode){(uint16_t)r, (uint16_t)i}; }
        }
    }
    return best;
}
typedef struct { uint32_t cost; int32_t id; } ApHeap;
static void ApPush(ApHeap* h, int* n, ApHeap v) {
    int i = (*n)++;
    for (; i && h[(i - 1) / 2].cost > v.cost; i = (i - 1) / 2) h[i] = h[(i - 1) / 2];
    h[i] = v;
}
static ApHeap ApPop(ApHeap* h, int* n) {
    const ApHeap top = h[0], v = h[--*n];
    int i = 0;
    for (int c; (c = i * 2 + 1) < *n; i = c) {
        if (c + 1 < *n && h[c + 1].cost < h[c].cost) c++;
        if (h[c].cost >= v.cost) break;
        h[i] = h[c];
    }
    h[i] = v;
    return top;
}
typedef struct { const int* base; const ApNode* name; uint32_t* cost; int32_t* next; ApHeap* heap; } ApWork;
// Jarak semua titik ke 'goal', dicari mundur. Sambungan a -> b tidak dipakai kalau a >= 0.
static void ApSearch(const char* paths, const ApWork* w, int goal, int a, int b) {
    for (int i = 0; i < w->base[AP_REGIONS]; i++) { w->cost[i] = UINT32_MAX; w->next[i] = AP_NONE; }
    int n = 0;
    w->cost[goal] = 0;
    ApPush(w->heap, &n, (ApHeap){0, goal});
    while (n) {
        const ApHeap h = ApPop(w->heap, &n);
        if (h.cost != w->cost[h.id]) continue; // sudah ada yang lebih dekat
        const ApNode at = w->name[h.id];
        const char* t = ApNodeAt(paths, at);
        for (int i = 0; i < ApLinks(t); i++) {
            ApNode from;
            int len;
            if (!ApNeighbour(paths, at, t, i, &from, &len)) break;
            const char* f = ApNodeAt(paths, from);
            if (!f || ApWater(f) != ApWater(t)) continue;
            const int id = w->base[from.region] + from.index;
            if (id == a && h.id == b) continue;
            const int speed = (uint8_t)f[0x21] >> 4 & 3;
            uint32_t k = (uint32_t)(len ? len : 1) * (speed == 2 ? 6 : speed == 0 ? 14 : 10); // jalan tol lebih disukai, gang tidak
            if (f[0x20] & 0x20) k = k * 4 + 500; // jalan yang dimatikan game
            if (ApParking(f)) k += 10000;
            if (!ApOneWayOk(paths, at, t, i, from)) k += 20000; // melawan arah hanya kalau tidak ada jalan lain
            if (h.cost + k >= w->cost[id]) continue;
            w->cost[id] = h.cost + k;
            w->next[id] = h.id;
            ApPush(w->heap, &n, (ApHeap){w->cost[id], id});
        }
    }
}
// Titik-titik sesudah 'start' sampai 'goal'. 'behind' = titik di belakang mobil, supaya tidak langsung putar balik.
// Hasilnya di-free pemanggil; NULL = tidak ada jalan.
static ApNode* ApRoute(const char* paths, ApNode behind, ApNode start, ApNode goal, int* count) {
    *count = 0;
    if (!ApNodeAt(paths, start) || !ApNodeAt(paths, goal)) return NULL;
    int base[AP_REGIONS + 1], edges = 0;
    base[0] = 0;
    for (int r = 0; r < AP_REGIONS; r++) {
        const char* n = AP_ARR(const char, 0x1008);
        const int c = n ? *(const int*)(paths + 0x20E8 + (size_t)r * 4) : 0;
        base[r + 1] = base[r] + c;
        for (int i = 0; i < c; i++) edges += ApLinks(n + i * 0x28);
    }
    const size_t total = (size_t)base[AP_REGIONS];
    ApNode* name = (ApNode*)malloc(total * sizeof(ApNode));
    ApWork w = {base, name, (uint32_t*)malloc(total * 4), (int32_t*)malloc(total * 4), (ApHeap*)malloc((size_t)(edges + 1) * sizeof(ApHeap))};
    ApNode* out = NULL;
    if (name && w.cost && w.next && w.heap) {
        for (int r = 0; r < AP_REGIONS; r++) for (int i = base[r]; i < base[r + 1]; i++) name[i] = (ApNode){(uint16_t)r, (uint16_t)(i - base[r])};
        const int s = base[start.region] + start.index, g = base[goal.region] + goal.index;
        const int back = ApNodeAt(paths, behind) ? base[behind.region] + behind.index : AP_NONE;
        ApSearch(paths, &w, g, AP_NONE, AP_NONE);
        if (back >= 0 && w.next[s] == back) { // lebih baik memutar sampai 800 m lebih jauh daripada putar balik di tempat
            const uint32_t turn = w.cost[s];
            ApSearch(paths, &w, g, s, back);
            if (w.cost[s] == UINT32_MAX || w.cost[s] > turn + 8000) ApSearch(paths, &w, g, AP_NONE, AP_NONE);
        }
        int len = 0;
        for (int i = w.next[s]; i >= 0; i = w.next[i]) len++;
        if (len) out = (ApNode*)malloc((size_t)len * sizeof(ApNode));
        if (out) { *count = len; int k = 0; for (int i = w.next[s]; i >= 0; i = w.next[i]) out[k++] = name[i]; }
    }
    free(name); free(w.cost); free(w.next); free(w.heap);
    return out;
}
