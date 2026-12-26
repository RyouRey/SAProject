// material.cpp - lihat material.h
#include "math/material.h"
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

namespace iris::material {

namespace {
struct MatType { const char* id; const char* en; float rough, f0, por; };
const MatType kTypes[TYPE_COUNT] =
{
    { "umum",    "generic",  -1.0f, -1.0f, -1.0f },   // hanya angka yang ditulis
    { "logam",   "metal",     0.35f, -1.0f,  0.0f },   // F0 = warna (konduktor), tanpa difus
    { "kaca",    "glass",     0.05f,  0.04f, 0.0f },   // n = 1.5
    { "daun",    "foliage",   0.60f,  0.03f, 0.0f },   // cahaya tembus dua sisi
    { "aspal",   "asphalt",   0.85f,  0.04f, 0.6f },
    { "beton",   "concrete",  0.80f,  0.04f, 0.5f },
    { "bata",    "brick",     0.85f,  0.04f, 0.6f },
    { "batu",    "stone",     0.70f,  0.04f, 0.3f },
    { "kayu",    "wood",      0.70f,  0.04f, 0.4f },
    { "rumput",  "grass",     0.90f,  0.03f, 0.3f },
    { "tanah",   "dirt",      0.95f,  0.04f, 0.8f },
    { "pasir",   "sand",      0.90f,  0.04f, 0.9f },
    { "keramik", "tile",      0.25f,  0.04f, 0.1f },
    { "plastik", "plastic",   0.40f,  0.04f, 0.0f },
    { "karet",   "rubber",    0.85f,  0.04f, 0.0f },
    { "cat",     "paint",     0.35f,  0.04f, 0.05f },
    { "kain",    "fabric",    0.95f,  0.03f, 0.7f },
    { "kabel",   "wire",      0.95f,  0.02f, 0.0f },   // garis tipis: tepinya boleh tembus supaya tidak putus-putus di kejauhan
};

uint32_t Q(float v, float scale)
{
    if(v < 0.0f) return 255u;
    float q = v / scale * 254.0f + 0.5f;
    return (uint32_t)(q < 0 ? 0 : q > 254 ? 254 : q);
}

uint32_t Hash(const char* s)                 // FNV-1a, huruf kecil
{
    uint32_t h = 2166136261u;
    for(; *s; ++s) h = (h ^ (uint32_t)tolower((unsigned char)*s)) * 16777619u;
    return h;
}

// nama persis ke tabel hash (yang pertama ditulis menang), pola ke daftar terpisah. Memori habis -> tanpa indeks
void BuildIndex(Db& db)
{
    int wild = 0, hn = 16;
    for(int i = 0; i < db.n; ++i) wild += strpbrk(db.rules[i].pat, "*?") != nullptr;
    while(hn < (db.n - wild) * 2) hn *= 2;
    db.index = (int*)calloc((size_t)(hn + wild), sizeof(int));
    if(!db.index) return;
    db.hashN = hn;
    for(int i = 0; i < db.n; ++i)
    {
        const char* p = db.rules[i].pat;
        if(strpbrk(p, "*?")) { db.index[hn + db.wildN++] = i; continue; }
        uint32_t h = Hash(p) & (uint32_t)(hn - 1);
        while(db.index[h] && strcasecmp(db.rules[db.index[h] - 1].pat, p)) h = (h + 1) & (uint32_t)(hn - 1);
        if(!db.index[h]) db.index[h] = i + 1;
    }
}
} // namespace

const char* TypeName(int t) { return t >= 0 && t < TYPE_COUNT ? kTypes[t].id : "?"; }

int FindType(const char* t)
{
    for(int i = 0; t && i < TYPE_COUNT; ++i)
        if(!strcasecmp(t, kTypes[i].id) || !strcasecmp(t, kTypes[i].en)) return i;
    return -1;
}

uint32_t Pack(int type, float rough, float f0, float por)
{
    if(type < 0 || type >= TYPE_COUNT) return 0;
    return Q(rough, 1.0f) | (Q(f0, 0.25f) << 8) | (Q(por, 1.0f) << 16) | ((uint32_t)(type + 2) << 24);
}

uint32_t PackDefault(int type)
{
    return type >= 0 && type < TYPE_COUNT ? Pack(type, kTypes[type].rough, kTypes[type].f0, kTypes[type].por) : 0;
}

void Unpack(uint32_t p, float out[4])
{
    if(!p) { out[0] = out[1] = out[2] = -1.0f; out[3] = 0.0f; return; }
    uint32_t r = p & 255u, f = (p >> 8) & 255u, o = (p >> 16) & 255u;
    out[0] = r == 255u ? -1.0f : (float)r / 254.0f;
    out[1] = f == 255u ? -1.0f : (float)f / 254.0f * 0.25f;
    out[2] = o == 255u ? -1.0f : (float)o / 254.0f;
    out[3] = (float)(p >> 24);
}

bool Glob(const char* p, const char* s)
{
    const char *star = nullptr, *ss = nullptr;
    while(*s)
    {
        if(*p == '*') { star = p++; ss = s; continue; }
        if(*p == '?' || (*p && tolower((unsigned char)*p) == tolower((unsigned char)*s))) { ++p; ++s; continue; }
        if(star) { p = star + 1; s = ++ss; continue; }
        return false;
    }
    while(*p == '*') ++p;
    return *p == 0;
}

int Parse(Db& db, const char* text, BadLineFn badFn, void* user)
{
    Free(db);
    if(!text) return 0;
    int line = 0;
    const char* p = text;
    while(*p)
    {
        const char* e = strchr(p, '\n');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        char buf[256];
        size_t c = n < sizeof(buf) - 1 ? n : sizeof(buf) - 1;
        memcpy(buf, p, c); buf[c] = 0; ++line;
        p = e ? e + 1 : p + n;
        if(char* h = strchr(buf, '#')) *h = 0;
        char* tok[5] = {};
        int nt = 0;
        char* save = nullptr;
        for(char* t = strtok_r(buf, " \t\r", &save); t && nt < 5; t = strtok_r(nullptr, " \t\r", &save)) tok[nt++] = t;
        if(nt == 0) continue;
        int type = nt >= 2 ? FindType(tok[1]) : -1;
        if(type < 0 || strlen(tok[0]) >= sizeof(Rule::pat))
        {
            ++db.bad;
            if(badFn) badFn(line, type < 0 ? "jenis tidak dikenal" : "pola terlalu panjang", user);
            continue;
        }
        float v[3] = { kTypes[type].rough, kTypes[type].f0, kTypes[type].por };
        for(int k = 0; k < 3; ++k)
            if(nt > 2 + k && strcmp(tok[2 + k], "-"))
            {
                float x = (float)atof(tok[2 + k]);
                v[k] = x < 0 ? 0 : (k == 1 ? fminf(x, 0.25f) : fminf(x, 1.0f));
            }
        if(db.n == db.cap)
        {
            int cap = db.cap ? db.cap * 2 : 64;
            Rule* r = (Rule*)realloc(db.rules, sizeof(Rule) * (size_t)cap);
            if(!r) break;
            db.rules = r; db.cap = cap;
        }
        Rule& r = db.rules[db.n++];
        memcpy(r.pat, tok[0], strlen(tok[0]) + 1);
        r.packed = Pack(type, v[0], v[1], v[2]);
    }
    BuildIndex(db);
    return db.n;
}

// aturan pertama yang cocok: nama persis dari tabel hash, pola hanya diperiksa kalau ditulis lebih dulu
uint32_t Lookup(const Db& db, const char* name)
{
    if(!name || !name[0]) return 0;
    if(!db.index)
    {
        for(int i = 0; i < db.n; ++i)
            if(Glob(db.rules[i].pat, name)) return db.rules[i].packed;
        return 0;
    }
    int best = db.n;
    for(uint32_t h = Hash(name) & (uint32_t)(db.hashN - 1); db.index[h]; h = (h + 1) & (uint32_t)(db.hashN - 1))
        if(!strcasecmp(db.rules[db.index[h] - 1].pat, name)) { best = db.index[h] - 1; break; }
    for(const int *w = db.index + db.hashN, *e = w + db.wildN; w < e && *w < best; ++w)
        if(Glob(db.rules[*w].pat, name)) return db.rules[*w].packed;
    return best < db.n ? db.rules[best].packed : 0;
}

void Free(Db& db)
{
    free(db.rules); free(db.index);
    db.rules = nullptr; db.index = nullptr;
    db.n = db.cap = db.bad = db.hashN = db.wildN = 0;
}

} // namespace iris::material
