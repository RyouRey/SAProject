// log.cpp - log IrisDX: logcat (plat::LogcatLine) + files/IrisDX.log dengan cap waktu monoton
#include "platform/log.h"
#include "platform/iris.h"
#include "platform/plat.h"
#include "platform/util.h"
#include <pthread.h>
#include <stdio.h>
#include <time.h>

namespace iris {

namespace {
FILE*           s_File = nullptr;
pthread_mutex_t s_Mtx  = PTHREAD_MUTEX_INITIALIZER;
uint64_t        s_Once[256];
int             s_NOnce = 0;
}

void LogOpen(bool toFile, const char* path)
{
    pthread_mutex_lock(&s_Mtx);
    if(s_File) { fclose(s_File); s_File = nullptr; }
    if(toFile && path) s_File = fopen(path, "w");
    if(s_File) fprintf(s_File, "%s %s\n", IRIS_NAME, IRIS_VERSION), fflush(s_File);
    s_NOnce = 0;
    pthread_mutex_unlock(&s_Mtx);
}

void LogClose()
{
    pthread_mutex_lock(&s_Mtx);
    if(s_File) fclose(s_File);
    s_File = nullptr;
    pthread_mutex_unlock(&s_Mtx);
}

bool LogToFile() { return s_File != nullptr; }

void LogV(const char* fmt, va_list ap)
{
    char buf[2048];
    vsnprintf(buf, sizeof(buf), fmt, ap);
    plat::LogcatLine(buf);
    pthread_mutex_lock(&s_Mtx);
    if(s_File)
    {
        timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
        fprintf(s_File, "[%6ld.%03ld] %s\n", (long)(t.tv_sec % 100000), t.tv_nsec / 1000000, buf);
        fflush(s_File);
    }
    pthread_mutex_unlock(&s_Mtx);
}

void Log(const char* fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    LogV(fmt, ap);
    va_end(ap);
}

void LogOnce(const char* fmt, ...)
{
    uint64_t h = FNV1a(fmt);
    pthread_mutex_lock(&s_Mtx);
    for(int i = 0; i < s_NOnce; ++i)
        if(s_Once[i] == h) { pthread_mutex_unlock(&s_Mtx); return; }
    if(s_NOnce < IRIS_COUNTOF(s_Once)) s_Once[s_NOnce++] = h;
    pthread_mutex_unlock(&s_Mtx);
    va_list ap; va_start(ap, fmt);
    LogV(fmt, ap);
    va_end(ap);
}

} // namespace iris
