// dirs.cpp - lihat iris.h
#include "platform/iris.h"
#include <stdio.h>
#include <string.h>

namespace iris {

Dirs g_Dirs;

static void Set(char* out, size_t cap, const char* dir)
{
    snprintf(out, cap, "%s", dir ? dir : "");
    for(size_t n = strlen(out); n > 1 && out[n - 1] == '/'; ) out[--n] = 0;
}

void SetDirs(const char* files, const char* configs)
{
    Set(g_Dirs.files, sizeof(g_Dirs.files), files);
    Set(g_Dirs.configs, sizeof(g_Dirs.configs), configs);
}

static PathBuf Join(const char* dir, const char* name)
{
    PathBuf p;
    snprintf(p.s, sizeof(p.s), "%s/%s", dir, name);
    return p;
}

PathBuf FilesPath(const char* name)   { return Join(g_Dirs.files, name); }
PathBuf ConfigsPath(const char* name) { return Join(g_Dirs.configs, name); }

} // namespace iris
