// app.h - akar komposisi Iris: satu-satunya tempat yang mengenal semua modul.
// Isinya: urutan bagian di Iris.ini, urutan init lapisan, dan pengaturan [Core].
#pragma once

namespace iris::app {

struct CoreSettings
{
    bool enabled;     // [Core] Enabled
    bool logToFile;   // [Core] LogToFile
};
extern CoreSettings g_Core;

// daftarkan semua bagian pengaturan (urutan = urutan di Iris.ini)
void RegisterConfig();

// OnModLoad: daftar pengaturan -> baca Iris.ini -> buka log -> tulis ulang Iris.ini -> init lapisan.
// false = Iris tidak aktif (dimatikan di [Core] atau ada yang gagal); alasannya sudah di log.
bool Start(const char* iniPath, const char* logPath);

// OnAllModsLoaded: semua mod (JPatch) sudah dimuat -> baca JPatch.ini & laporan kecocokan
void AllModsLoaded(const char* jpatchIni);

} // namespace iris::app
