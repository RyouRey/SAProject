#include "salimiter.h"
#include <stdio.h>
#include <stdarg.h>
#include <time.h>
#include <android/log.h>

static FILE* s_file = nullptr;

bool LogOpen(const char* dir) {
    char path[512], prev[512];
    snprintf(path, sizeof path, "%s/SALimiter.log", dir);
    snprintf(prev, sizeof prev, "%s/SALimiter.prev.log", dir);
    rename(path, prev); // log sesi sebelumnya (berguna setelah crash)
    s_file = fopen(path, "w");
    return s_file != nullptr;
}

void Log(const char* fmt, ...) {
    char msg[768];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    __android_log_print(ANDROID_LOG_INFO, "SALimiter", "%s", msg);
    if (!s_file) return;
    time_t t = time(nullptr);
    struct tm tmv;
    localtime_r(&t, &tmv);
    fprintf(s_file, "[%02d:%02d:%02d] %s\n", tmv.tm_hour, tmv.tm_min, tmv.tm_sec, msg);
    fflush(s_file); // langsung ditulis supaya selamat kalau game crash
}
