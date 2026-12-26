// config.cpp - tabel pengaturan tunggal: bawaan, baca & tulis configs/IrisDX.ini (lihat config.h)
//
// Aturan baca:
//   - "[Bagian]" dan "kunci = nilai", nama tidak peka huruf besar/kecil, ";" atau "#" di awal baris = komentar,
//     komentar di belakang nilai boleh asal didahului spasi ("Radius=60 ; meter")
//   - bool: 0/1, true/false, yes/no, on/off; int: bilangan bulat (2048 atau 2048.0); float: titik atau koma (0,5)
//   - nilai tidak terbaca -> bawaan; di luar batas -> dipotong; kunci/bagian tidak dikenal -> dibuang saat ditulis
//   - kunci ganda: yang terakhir dipakai
// Tulis: IrisDX.ini selalu dibangun ulang dari tabel (komentar, bawaan, batas, nilai sekarang); file hanya ditimpa
// kalau isinya berubah, lewat file sementara + rename.
#include "platform/config.h"
#include "platform/iris.h"
#include "platform/log.h"
#include "platform/util.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

namespace iris::cfg {

namespace {

const Section* s_Sec[64];
int            s_N = 0;

bool IEq(const char* a, const char* b) { return strcasecmp(a, b) == 0; }

float ClampKey(const Key* k, float v)
{
    if(k->type == Type::Bool) return v >= 0.5f ? 1.0f : 0.0f;
    if(k->type == Type::Int) v = (float)lrintf(v);
    if(v < k->lo) v = k->lo;
    if(v > k->hi) v = k->hi;
    return v;
}

void Store(const Key* k, float v)
{
    switch(k->type)
    {
        case Type::Bool:  *(bool*)k->ptr = v >= 0.5f; break;
        case Type::Int:   *(int*)k->ptr = (int)lrintf(v); break;
        case Type::Float: *(float*)k->ptr = v; break;
    }
}

char* Trim(char* s)
{
    while(*s && isspace((unsigned char)*s)) ++s;
    char* e = s + strlen(s);
    while(e > s && isspace((unsigned char)e[-1])) --e;
    *e = 0;
    return s;
}

bool ParseNumber(const char* s, double* out)
{
    char buf[64];
    size_t n = strlen(s);
    if(n == 0 || n >= sizeof(buf)) return false;
    for(size_t i = 0; i <= n; ++i) buf[i] = (s[i] == ',') ? '.' : s[i];
    char* end = nullptr;
    double d = strtod(buf, &end);
    if(end == buf || *end != 0 || !isfinite(d)) return false;
    *out = d;
    return true;
}

// teks nilai -> angka untuk jenis kunci; false = tidak terbaca
bool ParseValue(const Key* k, const char* s, float* out)
{
    if(k->type == Type::Bool)
    {
        static const char* const kTrue[]  = { "1", "true", "yes", "on" };
        static const char* const kFalse[] = { "0", "false", "no", "off" };
        for(const char* t : kTrue)  if(IEq(s, t)) { *out = 1.0f; return true; }
        for(const char* f : kFalse) if(IEq(s, f)) { *out = 0.0f; return true; }
        double d;
        if(ParseNumber(s, &d) && (d == 0.0 || d == 1.0)) { *out = (float)d; return true; }
        return false;
    }
    double d;
    if(!ParseNumber(s, &d)) return false;
    if(k->type == Type::Int)
    {
        if(fabs(d - nearbyint(d)) > 1e-6) return false;
        if(d < -2147483648.0 || d > 2147483647.0) { *out = d < 0 ? -3.0e38f : 3.0e38f; return true; }
        *out = (float)nearbyint(d);
        return true;
    }
    if(d < -3.0e38 || d > 3.0e38) { *out = d < 0 ? -3.0e38f : 3.0e38f; return true; }
    *out = (float)d;
    return true;
}

// batas log masalah per pembacaan (sisanya hanya dihitung)
struct IssueLog
{
    bool on;
    int  n = 0;
    void operator()(const char* fmt, ...) __attribute__((format(printf, 2, 3)))
    {
        if(!on || n++ >= 40) return;
        char buf[512];
        va_list ap; va_start(ap, fmt);
        vsnprintf(buf, sizeof(buf), fmt, ap);
        va_end(ap);
        Log("[config] %s", buf);
    }
};

void HelpLines(SB& sb, const char* help)
{
    if(!help || !*help) return;
    const char* p = help;
    while(*p)
    {
        const char* e = strchr(p, '\n');
        size_t l = e ? (size_t)(e - p) : strlen(p);
        sb.add(l ? "; " : ";");
        sb.add(p, l);
        sb.add("\n", 1);
        if(!e) break;
        p = e + 1;
    }
}

} // namespace

// ------------------------------------------------------------------ daftar bagian
void Reset() { s_N = 0; }

bool Register(const Section* s)
{
    if(!s || !s->name || s_N >= IRIS_COUNTOF(s_Sec)) return false;
    for(int i = 0; i < s_N; ++i)
        if(s_Sec[i] == s || IEq(s_Sec[i]->name, s->name)) return false;
    s_Sec[s_N++] = s;
    return true;
}

int SectionCount() { return s_N; }
const Section* SectionAt(int i) { return (i >= 0 && i < s_N) ? s_Sec[i] : nullptr; }

const Key* Find(const char* section, const char* key, const Section** outSection)
{
    for(int i = 0; i < s_N; ++i)
    {
        if(!IEq(s_Sec[i]->name, section)) continue;
        for(int j = 0; j < s_Sec[i]->count; ++j)
            if(IEq(s_Sec[i]->keys[j].name, key))
            {
                if(outSection) *outSection = s_Sec[i];
                return &s_Sec[i]->keys[j];
            }
        return nullptr;
    }
    return nullptr;
}

int Validate(char* report, int cap)
{
    SB sb;
    int bad = 0;
    auto issue = [&](const char* sec, const char* key, const char* what)
    {
        ++bad;
        sb.fmt("[%s] %s: %s\n", sec ? sec : "?", key ? key : "?", what);
    };
    for(int i = 0; i < s_N; ++i)
    {
        const Section* s = s_Sec[i];
        if(!*s->name) issue(s->name, "-", "nama bagian kosong");
        if(s->count <= 0 || !s->keys) issue(s->name, "-", "bagian tanpa kunci");
        for(int j = 0; j < s->count; ++j)
        {
            const Key* k = &s->keys[j];
            if(!k->name || !*k->name) { issue(s->name, "?", "nama kunci kosong"); continue; }
            for(int m = 0; m < j; ++m)
                if(IEq(s->keys[m].name, k->name)) issue(s->name, k->name, "kunci ganda");
            if(!k->ptr) issue(s->name, k->name, "tanpa variabel");
            if(!k->label || !*k->label) issue(s->name, k->name, "label kosong");
            if(!k->help || !*k->help) issue(s->name, k->name, "komentar kosong");
            if(!(k->lo <= k->hi)) issue(s->name, k->name, "batas terbalik");
            if(k->def < k->lo || k->def > k->hi) issue(s->name, k->name, "bawaan di luar batas");
            if(k->type == Type::Bool && k->def != 0.0f && k->def != 1.0f) issue(s->name, k->name, "bawaan bool bukan 0/1");
            if(k->type == Type::Int && (k->def != floorf(k->def) || k->lo != floorf(k->lo) || k->hi != floorf(k->hi)))
                issue(s->name, k->name, "int dengan nilai pecahan");
            if(k->type == Type::Float && !(k->step > 0.0f)) issue(s->name, k->name, "step float <= 0");
            if(k->when != LIVE && k->when != RESTART) issue(s->name, k->name, "when tidak dikenal");
        }
    }
    if(report && cap > 0)
    {
        const char* t = sb.c_str();
        snprintf(report, (size_t)cap, "%s", t);
    }
    return bad;
}

// ------------------------------------------------------------------ nilai
void ApplyDefaults()
{
    for(int i = 0; i < s_N; ++i)
        for(int j = 0; j < s_Sec[i]->count; ++j)
            Store(&s_Sec[i]->keys[j], s_Sec[i]->keys[j].def);
}

float Get(const Key* k)
{
    switch(k->type)
    {
        case Type::Bool:  return *(const bool*)k->ptr ? 1.0f : 0.0f;
        case Type::Int:   return (float)*(const int*)k->ptr;
        case Type::Float: return *(const float*)k->ptr;
    }
    return 0.0f;
}

void Set(const Key* k, float v) { Store(k, ClampKey(k, v)); }

void FormatValue(Type t, float v, char* out, int cap)
{
    if(t == Type::Bool) { snprintf(out, (size_t)cap, "%d", v >= 0.5f ? 1 : 0); return; }
    if(t == Type::Int)  { snprintf(out, (size_t)cap, "%ld", lrintf(v)); return; }
    if(v == 0.0f) v = 0.0f;   // -0 -> 0
    for(int p = 0; p <= 20; ++p)
    {
        snprintf(out, (size_t)cap, "%.*f", p, (double)v);
        if((float)strtod(out, nullptr) == v) return;
    }
    snprintf(out, (size_t)cap, "%.9g", (double)v);
}

// ------------------------------------------------------------------ berkas
LoadStats LoadText(const char* text, bool logIssues)
{
    LoadStats st;
    memset(&st, 0, sizeof(st));
    ApplyDefaults();

    int total = 0;
    int base[IRIS_COUNTOF(s_Sec)];
    for(int i = 0; i < s_N; ++i) { base[i] = total; total += s_Sec[i]->count; }
    bool* seen = (bool*)calloc((size_t)total + 1, 1);

    IssueLog issue{ logIssues };
    if(text)
    {
        size_t n = strlen(text);
        char* buf = (char*)malloc(n + 1);
        memcpy(buf, text, n + 1);
        int cur = -1;           // indeks bagian sekarang, -1 = belum ada, -2 = tidak dikenal
        char curName[64] = "";
        int lineNo = 0;
        for(char* line = buf; line && *line; )
        {
            char* nl = strchr(line, '\n');
            if(nl) *nl = 0;
            ++lineNo;
            char* s = Trim(line);
            line = nl ? nl + 1 : nullptr;
            if(!*s || *s == ';' || *s == '#') continue;
            if(*s == '[')
            {
                char* e = strchr(s, ']');
                if(!e) { ++st.invalid; issue("baris %d: bagian tanpa ']' dilewati", lineNo); cur = -2; continue; }
                *e = 0;
                char* name = Trim(s + 1);
                snprintf(curName, sizeof(curName), "%s", name);
                cur = -2;
                for(int i = 0; i < s_N; ++i) if(IEq(s_Sec[i]->name, name)) { cur = i; break; }
                if(cur == -2) { ++st.unknownSection; issue("[%s]: bagian tidak dikenal, dibuang", curName); }
                continue;
            }
            char* eq = strchr(s, '=');
            if(!eq) { ++st.invalid; issue("baris %d: bukan kunci=nilai, dilewati", lineNo); continue; }
            *eq = 0;
            char* key = Trim(s);
            char* val = eq + 1;
            for(char* c = val; *c; ++c)     // komentar di belakang nilai
                if((*c == ';' || *c == '#') && c > val && isspace((unsigned char)c[-1])) { *c = 0; break; }
            val = Trim(val);
            if(cur == -2) continue;          // isi bagian tidak dikenal: sudah dicatat sekali
            if(cur == -1) { ++st.unknownKey; issue("%s: kunci di luar bagian, dibuang", key); continue; }
            const Section* sec = s_Sec[cur];
            int idx = -1;
            for(int j = 0; j < sec->count; ++j) if(IEq(sec->keys[j].name, key)) { idx = j; break; }
            if(idx < 0) { ++st.unknownKey; issue("[%s] %s: kunci tidak dikenal, dibuang", sec->name, key); continue; }
            const Key* k = &sec->keys[idx];
            float v;
            if(!ParseValue(k, val, &v))
            {
                ++st.invalid;
                char d[32]; FormatValue(k->type, k->def, d, sizeof(d));
                issue("[%s] %s=%s: nilai tidak terbaca, pakai bawaan %s", sec->name, k->name, val, d);
                Store(k, k->def);
            }
            else
            {
                float c = ClampKey(k, v);
                if(c != v)
                {
                    ++st.clamped;
                    char a[32]; FormatValue(k->type, c, a, sizeof(a));
                    issue("[%s] %s=%s: di luar batas, dipotong ke %s", sec->name, k->name, val, a);
                }
                Store(k, c);
            }
            if(!seen[base[cur] + idx]) ++st.read;
            seen[base[cur] + idx] = true;
        }
        free(buf);
    }
    for(int i = 0; i < total; ++i) if(!seen[i]) ++st.missing;
    free(seen);
    return st;
}

LoadStats Load(const char* path, bool logIssues)
{
    char* text = nullptr;
    FILE* f = path ? fopen(path, "rb") : nullptr;
    if(f)
    {
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        if(n >= 0 && n < (16 << 20))
        {
            text = (char*)malloc((size_t)n + 1);
            size_t got = fread(text, 1, (size_t)n, f);
            text[got] = 0;
        }
        fclose(f);
    }
    LoadStats st = LoadText(text, logIssues);
    st.fileFound = text != nullptr;
    free(text);
    return st;
}

char* Render()
{
    SB sb;
    sb.fmt("; %s %s - pengaturan (configs/IrisDX.ini)\n", IRIS_NAME, IRIS_VERSION);
    sb.add("; File ini ditulis ulang tiap game dibuka: nilai kamu tetap, kunci yang tidak dikenal dibuang,\n"
           "; nilai di luar batas dipotong ke batas terdekat, kunci yang belum ada diisi nilai bawaan.\n"
           "; Perubahan berlaku setelah game dibuka ulang.\n");
    for(int i = 0; i < s_N; ++i)
    {
        const Section* s = s_Sec[i];
        sb.fmt("\n[%s]\n", s->name);
        HelpLines(sb, s->help);
        for(int j = 0; j < s->count; ++j)
        {
            const Key* k = &s->keys[j];
            char v[32], d[32], lo[32], hi[32];
            FormatValue(k->type, Get(k), v, sizeof(v));
            FormatValue(k->type, k->def, d, sizeof(d));
            sb.add("\n");
            HelpLines(sb, k->help);
            if(k->type == Type::Bool) sb.fmt("; bawaan %s (0/1)\n", d);
            else
            {
                FormatValue(k->type, k->lo, lo, sizeof(lo));
                FormatValue(k->type, k->hi, hi, sizeof(hi));
                sb.fmt("; bawaan %s (%s..%s)\n", d, lo, hi);
            }
            sb.fmt("%s=%s\n", k->name, v);
        }
    }
    return sb.release();
}

int Save(const char* path)
{
    char* text = Render();
    size_t n = strlen(text);
    int result = -1;
    FILE* f = fopen(path, "rb");
    if(f)
    {
        fseek(f, 0, SEEK_END);
        long old = ftell(f);
        fseek(f, 0, SEEK_SET);
        if(old == (long)n)
        {
            char* cur = (char*)malloc(n + 1);
            size_t got = fread(cur, 1, n, f);
            if(got == n && memcmp(cur, text, n) == 0) result = 0;
            free(cur);
        }
        fclose(f);
    }
    if(result != 0)
    {
        char tmp[512];
        snprintf(tmp, sizeof(tmp), "%s.tmp", path);
        FILE* w = fopen(tmp, "wb");
        if(w)
        {
            bool ok = fwrite(text, 1, n, w) == n;
            ok = (fclose(w) == 0) && ok;
            if(ok && rename(tmp, path) == 0) result = 1;
            else remove(tmp);
        }
    }
    free(text);
    return result;
}

} // namespace iris::cfg
