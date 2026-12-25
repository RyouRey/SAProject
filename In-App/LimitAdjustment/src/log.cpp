#include "limitadjustment.h"
#include "fix/fix.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <time.h>
#include <android/log.h>

static FILE* s_file = nullptr;
static char  s_early[16384];
static size_t s_earlyLen = 0;

bool LogOpen(const char* dir) {
    if (s_file) return true;
    char path[512], prev[512];
    snprintf(path, sizeof path, "%s/LimitAdjustment.log", dir);
    snprintf(prev, sizeof prev, "%s/LimitAdjustment.prev.log", dir);
    rename(path, prev); // log sesi sebelumnya (berguna setelah crash)
    s_file = fopen(path, "w");
    if (!s_file) return false;
    if (s_earlyLen) { fwrite(s_early, 1, s_earlyLen, s_file); fflush(s_file); }
    return true;
}

void Log(const char* fmt, ...) {
    char msg[768], line[832];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    __android_log_print(ANDROID_LOG_INFO, "LimitAdjustment", "%s", msg);
    time_t t = time(nullptr);
    struct tm tmv;
    localtime_r(&t, &tmv);
    snprintf(line, sizeof line, "[%02d:%02d:%02d] %s\n", tmv.tm_hour, tmv.tm_min, tmv.tm_sec, msg);
    size_t n = strlen(line);
    if (s_file) { fwrite(line, 1, n, s_file); fflush(s_file); } // langsung ditulis, selamat bila crash
    else if (s_earlyLen + n < sizeof s_early) { memcpy(s_early + s_earlyLen, line, n); s_earlyLen += n; }
}

void FixLog(const char* line) { Log("%s", line); }
