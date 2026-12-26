// util.h - alat kecil tanpa STL (build Termux tanpa libc++_shared)
#pragma once
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace iris {

// string builder; buffer dilepas di destruktor kecuali release()
struct SB
{
    char*  p   = nullptr;
    size_t len = 0;
    size_t cap = 0;

    SB() = default;
    SB(const SB&) = delete;
    SB& operator=(const SB&) = delete;
    ~SB() { free(p); }

    void reserve(size_t n)
    {
        if(n + 1 <= cap) return;
        size_t nc = cap ? cap : 1024;
        while(nc < n + 1) nc *= 2;
        p = (char*)realloc(p, nc);
        cap = nc;
    }
    SB& add(const char* s, size_t l)
    {
        reserve(len + l);
        memcpy(p + len, s, l);
        len += l;
        p[len] = 0;
        return *this;
    }
    SB& add(const char* s) { return add(s, strlen(s)); }
    SB& line(const char* s) { add(s); return add("\n", 1); }
    SB& fmt(const char* f, ...) __attribute__((format(printf, 2, 3)))
    {
        va_list ap; va_start(ap, f);
        va_list aq; va_copy(aq, ap);
        int n = vsnprintf(nullptr, 0, f, ap);
        va_end(ap);
        if(n > 0)
        {
            reserve(len + (size_t)n);
            vsnprintf(p + len, (size_t)n + 1, f, aq);
            len += (size_t)n;
        }
        va_end(aq);
        return *this;
    }
    const char* c_str()
    {
        if(!p) { reserve(0); p[0] = 0; }
        return p;
    }
    // lepas kepemilikan buffer (pemanggil yang free)
    char* release() { c_str(); char* r = p; p = nullptr; len = cap = 0; return r; }
};

static inline uint64_t FNV1a(const char* s, uint64_t h = 0xcbf29ce484222325ULL)
{
    while(*s) { h ^= (uint8_t)*s++; h *= 0x100000001b3ULL; }
    return h;
}

static inline uint64_t FNV1a(const void* data, size_t n, uint64_t h = 0xcbf29ce484222325ULL)
{
    const uint8_t* b = (const uint8_t*)data;
    for(size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 0x100000001b3ULL; }
    return h;
}

} // namespace iris
