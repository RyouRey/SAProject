// iris.h - identitas & path IrisDX, dipakai semua lapisan.
// Versi juga tertulis di MYMOD (app/main.cpp, AML tidak bisa memakai makro); uji host memastikan keduanya sama.
#pragma once

#define IRIS_NAME    "IrisDX"
#define IRIS_VERSION "2.0.2"

namespace iris {

// Folder data game menurut AML (nama paketnya bebas): .../Android/data/<paket>/files dan .../configs.
struct Dirs
{
    char files[256];
    char configs[256];
};
extern Dirs g_Dirs;
void SetDirs(const char* files, const char* configs);     // garis miring di ujung dibuang
struct PathBuf { char s[384]; operator const char*() const { return s; } };
PathBuf FilesPath(const char* name);                      // files/<name>
PathBuf ConfigsPath(const char* name);                    // configs/<name>

} // namespace iris

#define IRIS_COUNTOF(a) ((int)(sizeof(a) / sizeof((a)[0])))
