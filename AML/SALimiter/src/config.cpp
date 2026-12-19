#include "salimiter.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Config g_cfg;

static const char kDefault[] =
    "; SALimiter v" SAL_VERSION " - tahap 1 (hanya memantau, belum mengubah limit)\n"
    "enabled=1\n"
    "; jeda baris ringkas FPS + memory (detik)\n"
    "status_interval=10\n"
    "; jeda tabel lengkap (detik)\n"
    "table_interval=60\n"
    "; peringatan saat pemakaian mencapai persen ini\n"
    "warn_percent=90\n";

static int Clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

bool ConfigLoad(const char* dir) {
    char path[512], line[256];
    snprintf(path, sizeof path, "%s/SALimiter.ini", dir);
    FILE* f = fopen(path, "r");
    if (!f) {
        f = fopen(path, "w");
        if (f) { fputs(kDefault, f); fclose(f); }
        return false;
    }
    while (fgets(line, sizeof line, f)) {
        char* p = line;
        while (*p == ' ' || *p == '\t') p++;
        char* eq = strchr(p, '=');
        if (*p == ';' || *p == '#' || !eq) continue;
        char* end = eq;
        while (end > p && (end[-1] == ' ' || end[-1] == '\t')) end--;
        *end = 0;
        int v = atoi(eq + 1);
        if      (!strcmp(p, "enabled"))         g_cfg.enabled        = v != 0;
        else if (!strcmp(p, "status_interval")) g_cfg.statusInterval = Clamp(v, 1, 3600);
        else if (!strcmp(p, "table_interval"))  g_cfg.tableInterval  = Clamp(v, 5, 3600);
        else if (!strcmp(p, "warn_percent"))    g_cfg.warnPercent    = Clamp(v, 1, 100);
    }
    fclose(f);
    return true;
}
