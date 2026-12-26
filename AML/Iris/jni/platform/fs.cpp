// fs.cpp - lihat fs.h
#include "platform/fs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

namespace iris::fs {

void MakeDirs(const char* path)
{
    char p[512];
    snprintf(p, sizeof(p), "%s", path);
    for(char* c = p + 1; *c; ++c)
        if(*c == '/') { *c = 0; mkdir(p, 0755); *c = '/'; }
    mkdir(p, 0755);
}

bool WriteText(const char* path, const char* text)
{
    FILE* f = fopen(path, "wb");
    if(!f) return false;
    size_t n = strlen(text);
    bool ok = fwrite(text, 1, n, f) == n;
    return (fclose(f) == 0) && ok;
}

char* ReadText(const char* path)
{
    FILE* f = fopen(path, "rb");
    if(!f) return nullptr;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if(n < 0) { fclose(f); return nullptr; }
    char* b = (char*)malloc((size_t)n + 1);
    size_t got = fread(b, 1, (size_t)n, f);
    b[got] = 0;
    fclose(f);
    return b;
}

bool Exists(const char* path) { return access(path, F_OK) == 0; }

int ReadSmall(const char* path, char* buf, int cap)
{
    if(cap <= 0) return -1;
    buf[0] = 0;
    FILE* f = fopen(path, "rb");
    if(!f) return -1;
    size_t got = 0;
    while(got + 1 < (size_t)cap)
    {
        size_t r = fread(buf + got, 1, (size_t)cap - 1 - got, f);
        if(!r) break;
        got += r;
    }
    buf[got] = 0;
    fclose(f);
    return (int)got;
}

} // namespace iris::fs
