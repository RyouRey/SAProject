// main.cpp - IrisDX (libIrisDX.so): lem AML untuk GTA SA Android 2.10 arm64.
// Hanya file ini yang memakai header AML. Isi: identitas mod, plat:: (antarmuka platform/plat.h), titik masuk.
#include <mod/amlmod.h>
#include <mod/logger.h>
#include "app/app.h"
#include "platform/iris.h"
#include "platform/plat.h"

// versi di sini harus sama dengan IRIS_VERSION (platform/iris.h)
MYMOD(net.iris.dx, IrisDX, 2.0.2, Iris)
// tanpa NEEDGAME: nama paket launcher bebas. Game yang salah ditolak di game::Open (simbol libGTASA)

namespace iris::plat {

void      LogcatLine(const char* line)                        { logger->Info("%s", line); }
void*     LibHandle(const char* lib)                          { return aml->GetLibHandle(lib); }
uintptr_t LibBase(const char* lib)                            { return aml->GetLib(lib); }
uintptr_t Sym(void* handle, const char* name)                 { return aml->GetSym(handle, name); }
bool      Hook(void* target, void* fn, void** orig)           { return aml->Hook(target, fn, orig); }
void      Unprotect(uintptr_t addr, size_t len)               { aml->Unprot(addr, len); }
void      Write(uintptr_t dst, const void* src, size_t len)   { aml->Write(dst, (uintptr_t)src, len); }

} // namespace iris::plat

ON_MOD_PRELOAD()
{
    logger->SetTag("IrisDX");
}

ON_MOD_LOAD()
{
    iris::SetDirs(aml->GetAndroidDataPath(), aml->GetConfigPath());
    // Iris & IrisDX sama-sama mengganti semua shader game: hanya satu yang boleh aktif
    iris::app::Start(iris::ConfigsPath("IrisDX.ini"), iris::FilesPath("IrisDX.log"), aml->HasMod("net.iris.core"));
}

ON_ALL_MODS_LOAD()
{
    iris::app::AllModsLoaded(iris::ConfigsPath("JPatch.ini"));
}
