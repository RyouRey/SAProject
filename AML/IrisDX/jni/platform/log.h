// log.h - log IrisDX: logcat + files/IrisDX.log
#pragma once
#include <stdarg.h>

namespace iris {

// buka files/IrisDX.log (ditimpa tiap game dibuka) kalau toFile; logcat selalu
void LogOpen(bool toFile, const char* path);
void LogClose();
bool LogToFile();

// satu baris, gaya printf. Aman dari banyak thread. Baris > 2047 karakter dipotong.
void Log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void LogV(const char* fmt, va_list ap);

// satu kali per kunci (mis. "[game] simbol X tidak ada"): kunci = teks format; maksimal 256 kunci berbeda
void LogOnce(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

} // namespace iris
