#include "limitadjustment.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Config g_cfg;

static int Clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

struct Key { const char* name; int* value; int lo, hi; bool zeroOk; const char* note; bool seen; };
static Key s_keys[] = {
    {"enabled", &g_cfg.enabled, 0, 1, true, "0 = matikan library ini", false},
    {"model_memory_mb", &g_cfg.modelMemoryMb, 50, 1024, true,
     "Batas bawah memory model (MB). Nilai stream.ini yang lebih besar tidak diturunkan. 0 = ikut stream.ini", false},
    {"texture_budget", &g_cfg.textureBudget, 45, 1024, true,
     "Texture yang boleh tersimpan, dihitung setara jumlah texture 1024x1024. Asli 45. 0 = asli", false},
    {"texture_speed", &g_cfg.textureSpeed, 225, 20000, true,
     "Kecepatan muat texture (ribu texel per detik). Asli 768. Terlalu tinggi = patah-patah. 0 = asli", false},
    {"files_first", &g_cfg.filesFirst, 0, 1, true,
     "1 = file mod di folder files/ didahulukan dari file di dalam APK", false},
    {"game_cache", &g_cfg.gameCache, 0, 1, true,
     "1 = pakai cache CINFO.BIN dan MINFO.BIN (start sedikit lebih cepat). 0 = selalu dihitung ulang, aman saat limit atau mod peta berubah (seperti FLA)", false},
    {"ped_limit", &g_cfg.pedLimit, 140, 1000, true, "Jumlah pejalan kaki yang bisa hidup bersamaan. Asli 140. 0 = asli", false},
    {"vehicle_limit", &g_cfg.vehicleLimit, 110, 1000, true, "Jumlah kendaraan yang bisa hidup bersamaan. Asli 110. 0 = asli", false},
    {"ped_models", &g_cfg.pedModels, 278, 5000, true, "Jumlah jenis model pejalan kaki. Asli 278. 0 = asli", false},
    {"vehicle_models", &g_cfg.vehicleModels, 212, 5000, true, "Jumlah jenis model kendaraan. Asli 212. 0 = asli", false},
    {"object_limit", &g_cfg.objectLimit, 350, 2000, true, "Jumlah objek hidup bersamaan. Asli 350. 0 = asli", false},
    {"building_limit", &g_cfg.buildingLimit, 14000, 32000, true, "Jumlah bangunan. Asli 14000. 0 = asli", false},
    {"dummy_limit", &g_cfg.dummyLimit, 3500, 32000, true, "Jumlah dummy (benda jalanan yang belum aktif). Asli 3500. 0 = asli", false},
    {"colmodel_limit", &g_cfg.colModelLimit, 10150, 32000, true, "Jumlah model tabrakan. Asli 10150. 0 = asli", false},
    {"extra_models", &g_cfg.extraModels, 1, 5000, true, "Tambahan jenis model bangunan/objek/senjata/dll. 0 = asli", false},
    {"visible_limit", &g_cfg.visibleLimit, 1000, 10000, true, "Benda yang digambar per frame. Asli 1000. 0 = asli", false},
    {"alpha_limit", &g_cfg.alphaLimit, 200, 5000, true, "Benda transparan yang diurutkan per frame. Asli 200. 0 = asli", false},
    {"corona_limit", &g_cfg.coronaLimit, 64, 2048, true, "Cahaya lampu (corona) bersamaan. Asli 64. 0 = asli", false},
    {"img_limit", &g_cfg.imgLimit, 8, 32, true, "Jumlah arsip IMG. Asli 8, maksimum 32. 0 = asli", false},
    {"instance_limit", &g_cfg.instanceLimit, 1500, 10000, true, "Benda yang modelnya aktif di memori. Asli 1500. 0 = asli", false},
    {"reference_limit", &g_cfg.referenceLimit, 3000, 50000, true, "Referensi antar benda. Asli 3000. 0 = asli", false},
    {"shadow_limit", &g_cfg.shadowLimit, 48, 512, true, "Bayangan bersamaan. Asli 48. 0 = asli", false},
    {"realtime_shadows", &g_cfg.rtShadows, 40, 200, true, "Slot bayangan real-time (ped dan kendaraan). Asli 40. 0 = asli", false},
    {"realtime_shadows_shown", &g_cfg.rtShadowsShown, 12, 64, true, "Bayangan real-time terdekat yang digambar. Asli 12. Makin banyak makin berat untuk GPU. 0 = asli", false},
    {"occluder_limit", &g_cfg.occluderLimit, 1000, 4000, true, "Occluder di peta (penutup pandangan). Asli 1000. 0 = asli", false},
    {"active_occluders", &g_cfg.activeOccluders, 28, 256, true, "Occluder aktif per frame. Asli 28. 0 = asli", false},
    {"cull_zone_limit", &g_cfg.cullZoneLimit, 1300, 10000, true, "Cull zone di peta. Asli 1300. 0 = asli", false},
    {"object_info_limit", &g_cfg.objectInfoLimit, 160, 5000, true, "Baris fisika di object.dat. Asli 160. 0 = asli", false},
    {"collision_links", &g_cfg.collisionLinks, 50, 1000, true, "Cache bentuk tabrakan. Asli 50. 0 = asli", false},
    {"envmap_limit", &g_cfg.envMapLimit, 4096, 65536, true, "Data pantulan cat kendaraan. Asli 4096. 0 = asli", false},
    {"water_limit", &g_cfg.waterLimit, 1021, 20000, true, "Titik air di water.dat (quad dan segitiga ikut). Asli 1021. 0 = asli", false},
    {"water_blocks", &g_cfg.waterBlocks, 70, 1000, true, "Blok air di luar peta per frame. Asli 70. 0 = asli", false},
    {"car_colors", &g_cfg.carColors, 128, 256, true, "Warna di carcols.dat. Asli 128, maksimum 256. 0 = asli", false},
    {"timecyc_boxes", &g_cfg.timecycBoxes, 32, 1000, true, "Kotak timecyc di peta. Asli 32. 0 = asli", false},
    {"particle_limit", &g_cfg.particleLimit, 1000, 20000, true, "Partikel efek bersamaan. Asli 1000. 0 = asli", false},
    {"handling_limit", &g_cfg.handlingLimit, 1, 1000, true, "Nama handling BARU di handling.cfg, di luar 210 bawaan. 0 = asli", false},
    {"handling_anim_groups", &g_cfg.handlingAnimGroups, 30, 255, true, "Grup animasi kendaraan (baris ^ di handling.cfg). Asli 30. 0 = asli", false},
    {"peds_per_group", &g_cfg.pedsPerGroup, 21, 63, true, "Ped per baris di pedgrp.dat. Asli 21. 0 = asli", false},
    {"cars_per_group", &g_cfg.carsPerGroup, 23, 31, true, "Kendaraan per baris di cargrp.dat. Asli 23, maksimum 31. 0 = asli", false},
    {"zone_limit", &g_cfg.zoneLimit, 380, 2000, true, "Zona navigasi (info.zon). Asli 380. 0 = asli", false},
    {"map_zone_limit", &g_cfg.mapZoneLimit, 39, 1024, true, "Zona peta (map.zon). Asli 39, dibulatkan ke kelipatan 128. 0 = asli", false},
    {"audio_zone_limit", &g_cfg.audioZoneLimit, 158, 5000, true, "Zona audio (auzo). Asli 158. 0 = asli", false},
    {"cover_limit", &g_cfg.coverLimit, 100, 2048, true, "Titik berlindung ped. Asli 100, dibulatkan ke kelipatan 512. 0 = asli", false},
    {"melee_combos", &g_cfg.meleeCombos, 0, 1, true, "1 = 30 combo di melee.dat (asli 13). Yang baru dipanggil dari weapon.dat dengan nama COMBO_14 s.d. COMBO_30", false},
    {"ipl_index_limit", &g_cfg.iplIndexLimit, 40, 256, true, "File IPL teks yang punya pasangan IPL biner di IMG. Asli 40. 0 = asli", false},
    {"ipl_inst_limit", &g_cfg.iplInstLimit, 4096, 100000, true, "Baris inst per file IPL. Asli 4096. 0 = asli", false},
    {"special_dir", &g_cfg.specialDir, 550, 20000, true, "Model khusus di gta3.img yang dipanggil lewat nama. Asli 550. 0 = asli", false},
    {"cutscene_dir", &g_cfg.cutsceneDir, 512, 20000, true, "File di cuts.img. Asli 512. 0 = asli", false},
    {"clothes_dir", &g_cfg.clothesDir, 550, 20000, true, "File di player.img (baju CJ). Asli 550. 0 = asli", false},
    {"pickup_limit", &g_cfg.pickupLimit, 620, 1800, true, "Pickup (senjata, uang, rumah, dll). Asli 620, maksimum 1800. 0 = asli", false},
    {"car_generator_limit", &g_cfg.carGenLimit, 500, 4000, true, "Titik parkir kendaraan. Asli 500. 0 = asli", false},
    {"radar_limit", &g_cfg.radarLimit, 250, 1000, true, "Ikon di radar dan peta. Asli 250. 0 = asli", false},
    {"entry_exit_limit", &g_cfg.entryExitLimit, 455, 4000, true, "Pintu masuk/keluar interior (enex). Asli 455. 0 = asli", false},
    {"stunt_jump_limit", &g_cfg.stuntJumpLimit, 256, 4000, true, "Stunt jump. Asli 256. 0 = asli", false},
    {"set_piece_limit", &g_cfg.setPieceLimit, 210, 4000, true, "Set piece (polisi yang muncul di titik tertentu). Asli 210. 0 = asli", false},
    {"restart_limit", &g_cfg.restartLimit, 10, 1000, true, "Titik muncul kembali di rumah sakit dan di kantor polisi. Asli 10. 0 = asli", false},
    {"scm_main_size", &g_cfg.scmMainSize, 270000, 4000000, true, "Ukuran bagian MAIN di main.scm (byte). Asli 270000. 0 = asli. Kalau diubah, save yang dibuat di tengah misi dengan ukuran lain tidak cocok lagi", false},
    {"scm_mission_size", &g_cfg.scmMissionSize, 69000, 1000000, true, "Ukuran satu misi di main.scm (byte). Asli 69000. 0 = asli", false},
    {"running_scripts", &g_cfg.runningScripts, 96, 1000, true, "Script yang berjalan bersamaan. Asli 96. 0 = asli", false},
    {"mission_cleanup", &g_cfg.missionCleanup, 75, 127, true, "Daftar yang dibersihkan sesudah misi. Asli 75, maksimum 127. 0 = asli", false},
    {"used_objects", &g_cfg.usedObjects, 395, 20000, true, "Nama objek yang dipakai main.scm. Asli 395. 0 = asli", false},
    {"script_brains", &g_cfg.scriptBrains, 70, 127, true, "Script yang menempel di objek/ped. Asli 70, maksimum 127. 0 = asli", false},
    {"switch_cases", &g_cfg.switchCases, 0, 1, true, "1 = 255 case per switch di script (asli 75)", false},
    {"id_system", &g_cfg.idSystem, 0, 1, true, "1 = nomor ID berkas streaming digeser supaya batas di bawah ini bisa naik. 0 = semuanya asli", false},
    {"model_ids", &g_cfg.modelIds, 20000, 26000, true, "Nomor model (ID di file IDE). Asli 20000. Total seluruh berkas dibatasi 32767. 0 = asli", false},
    {"txd_files", &g_cfg.txdFiles, 5000, 11000, true, "Jumlah TXD. Asli 5000. 0 = asli", false},
    {"col_files", &g_cfg.colFiles, 255, 2000, true, "Jumlah file COL. Asli 255. 0 = asli", false},
    {"ipl_files", &g_cfg.iplFiles, 256, 2000, true, "Jumlah file IPL biner di IMG (*_stream*.ipl). Asli 256. 0 = asli", false},
    {"ifp_files", &g_cfg.ifpFiles, 180, 1000, true, "Jumlah file animasi IFP. Asli 180. 0 = asli", false},
    {"animations", &g_cfg.animations, 2500, 30000, true, "Jumlah animasi di semua IFP. Asli 2500. 0 = asli", false},
    {"car_recordings", &g_cfg.carRecordings, 475, 3000, true, "Rekaman jalur kendaraan (RRR). Asli 475. 0 = asli", false},
    {"img_scripts", &g_cfg.imgScripts, 82, 200, true, "Script di script.img. Asli 82, maksimum 200. 0 = asli", false},
    {"world_size", &g_cfg.worldSize, 6000, 12000, true, "Lebar dunia. 12000 = koordinat -6000 s.d. 6000, 6000 atau 0 = asli (-3000 s.d. 3000). Nilai di antaranya dianggap 12000", false},
    {"tracks_big", &g_cfg.tracksBig, 0, 1, true, "1 = berkas rel kereta tracks*.dat boleh sampai 1 MB (asli 46384 byte)", false},
    {"frame_pacing", &g_cfg.framePacing, 0, 1, true, "1 = awal tiap frame disamakan dengan refresh layar supaya gerakan lebih rata. 0 = pembatas asli game", false},
    {"fps_limit", &g_cfg.fpsLimit, 20, 240, true, "Batas FPS, isi dengan jumlah FPS (30, 40, 60), bukan 1. 0 = ikut game (30). Paling kecil 20. Di atas 30 sebagian fisika game bisa berubah. Dibulatkan ke pembagi refresh layar", false},
    {"exact_clock", &g_cfg.exactClock, 0, 1, true, "1 = jam game tepat di FPS tinggi (aslinya sekitar 4% lebih lambat di 60 dan 120 FPS)", false},
    {"vsync", &g_cfg.vsync, 0, 1, true, "1 = ikut game (VSync nyala). 0 = minta VSync dimatikan", false},
    {"cpu_all_cores", &g_cfg.cpuAllCores, 0, 1, true,
     "1 = thread game boleh memakai semua core CPU (pengganti libthreadfix)", false},
    {"asset_crashlog", &g_cfg.assetCrashLog, 0, 1, true, "1 = kalau game crash, tulis assetscrash.log: aset apa yang sedang dipakai", false},
    {"dyno", &g_cfg.dyno, 0, 1, true, "1 = ukur waktu tiap bagian frame (proses game, scan dunia, gambar dunia, render thread) dan tulis ke log. Untuk mencari bagian yang paling berat", false},
    {"dyno_interval", &g_cfg.dynoInterval, 5, 3600, false, "Jeda laporan dyno di log (detik)", false},
    {"status_interval", &g_cfg.statusInterval, 1, 3600, false, "Jeda baris ringkas di log (detik)", false},
    {"table_interval", &g_cfg.tableInterval, 5, 3600, false, "Jeda tabel lengkap di log (detik)", false},
    {"warn_percent", &g_cfg.warnPercent, 1, 100, false, "Peringatan saat limit terpakai sekian persen", false},
};

static void IniPath(char* out, size_t n, const char* dir) { snprintf(out, n, "%s/LimitAdjustment.ini", dir); }

bool ConfigLoad(const char* dir) {
    char path[512], line[256];
    IniPath(path, sizeof path, dir);
    FILE* f = fopen(path, "r");
    if (!f) return false;
    while (fgets(line, sizeof line, f)) {
        char* p = line;
        while (*p == ' ' || *p == '\t') p++;
        char* eq = strchr(p, '=');
        if (*p == ';' || *p == '#' || !eq) continue;
        char* end = eq;
        while (end > p && (end[-1] == ' ' || end[-1] == '\t')) end--;
        *end = 0;
        int v = atoi(eq + 1);
        for (auto& k : s_keys)
            if (!strcmp(p, k.name)) {
                k.seen = true;
                *k.value = (v == 0 && k.zeroOk) ? 0 : Clamp(v, k.lo, k.hi);
                if (k.value == &g_cfg.fpsLimit) { // ini jumlah FPS, bukan saklar: 1 jangan diam-diam jadi 20
                    g_cfg.fpsRejected = v && v < k.lo ? v : 0;
                    if (g_cfg.fpsRejected) *k.value = 0;
                }
            }
    }
    fclose(f);
    return true;
}

void ConfigWriteMissing(const char* dir) {
    int missing = 0;
    for (auto& k : s_keys) missing += !k.seen;
    if (!missing) return;
    char path[512];
    IniPath(path, sizeof path, dir);
    FILE* f = fopen(path, "a");
    if (!f) return;
    for (auto& k : s_keys)
        if (!k.seen) { fprintf(f, "\n; %s\n%s=%d\n", k.note, k.name, *k.value); k.seen = true; }
    fclose(f);
    Log("LimitAdjustment.ini: %d pengaturan baru ditambahkan", missing);
}
