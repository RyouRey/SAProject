// app.h - akar komposisi IrisDX: satu-satunya tempat yang mengenal semua modul.
// Isinya: urutan bagian di IrisDX.ini, urutan init lapisan, dan pengaturan [Core].
#pragma once

namespace iris::app {

struct CoreSettings
{
    bool enabled;     // [Core] Enabled
    bool logToFile;   // [Core] LogToFile
};
extern CoreSettings g_Core;

// daftarkan semua bagian pengaturan (urutan = urutan di IrisDX.ini)
void RegisterConfig();

// OnModLoad: daftar pengaturan -> baca IrisDX.ini -> buka log -> tulis ulang IrisDX.ini -> init lapisan.
// irisLoaded = libIris.so ikut terpasang: IrisDX tidak memasang apa pun. false = tidak aktif; alasannya sudah di log.
bool Start(const char* iniPath, const char* logPath, bool irisLoaded);

// OnAllModsLoaded: semua mod (JPatch) sudah dimuat -> baca JPatch.ini & laporan kecocokan
void AllModsLoaded(const char* jpatchIni);

} // namespace iris::app
