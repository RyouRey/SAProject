// S11: cadangan save. Bagian berkasnya saja, tanpa game, supaya bisa diuji di PC (test/save_guard.c).
//   <save>.tmp    sedang ditulis (S5)
//   <save>.bak    save sebelumnya di slot yang sama, selalu utuh
//   <save>.rusak  save rusak yang sudah digantikan cadangannya

// Sama dengan CGenericGameStorage::CheckDataNotCorrupt: jumlah semua byte = 4 byte terakhir.
static bool SvValid(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    static unsigned char b[32768]; // hanya dipakai thread game
    unsigned char tail[4] = {0};
    uint32_t sum = 0;
    size_t total = 0, n;
    bool ok = true;
    while ((n = fread(b, 1, sizeof b, f)) > 0) {
        if (!total && (n < 5 || memcmp(b, "BLOCK", 5))) { ok = false; break; }
        for (size_t i = 0; i < n; i++) sum += b[i];
        if (n >= 4) memcpy(tail, b + n - 4, 4);
        else { memmove(tail, tail + n, 4 - n); memcpy(tail + 4 - n, b, n); }
        total += n;
    }
    ok = ok && !ferror(f) && total > 1000;
    fclose(f);
    uint32_t want;
    memcpy(&want, tail, 4);
    return ok && sum - tail[0] - tail[1] - tail[2] - tail[3] == want;
}
static void SvSync(const char* path) {
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd >= 0) { fsync(fd); close(fd); }
}
static bool SvCopy(const char* from, const char* to) {
    FILE *i = fopen(from, "rb"), *o = i ? fopen(to, "wb") : NULL;
    static unsigned char b[32768];
    size_t n;
    bool ok = o != NULL;
    while (ok && (n = fread(b, 1, sizeof b, i)) > 0) ok = fwrite(b, 1, n, o) == n;
    if (i) { ok = ok && !ferror(i); fclose(i); }
    if (o && fclose(o)) ok = false;
    if (ok) SvSync(to); else if (o) unlink(to);
    return ok;
}
// tmp sudah selesai ditulis. Save lama jadi .bak (kalau utuh), baru tmp menggantikannya. false = save lama tetap di tempatnya
static bool SvCommit(const char* tmp, const char* path) {
    // yang baru hanya ditolak kalau ada yang lama dan utuh: penyimpanan tidak pernah terhalang oleh pemeriksaan ini sendiri
    const bool old = SvValid(path);
    if (old && !SvValid(tmp)) { unlink(tmp); errno = EIO; return false; }
    SvSync(tmp);
    char bak[640];
    const bool keep = old && snprintf(bak, sizeof bak, "%s.bak", path) < (int)sizeof bak && rename(path, bak) == 0;
    if (rename(tmp, path) == 0) return true;
    const int e = errno;
    if (keep) rename(bak, path);
    errno = e;
    return false;
}
// Sekali saat game mulai, sebelum save mana pun dibaca.
static bool SvRecover(const char* dir) { // false = foldernya belum bisa dibuka
    DIR* d = opendir(dir);
    if (!d) return false;
    char list[40][64]; // namanya dikumpulkan dulu: isi folder berubah selama diperbaiki
    int n = 0;
    for (struct dirent* e; n < 40 && (e = readdir(d));) {
        const size_t l = strlen(e->d_name);
        if (l >= sizeof list[0] - 8) continue;
        const bool tmp = l > 6 && !strcmp(e->d_name + l - 6, ".b.tmp"), bak = l > 6 && !strcmp(e->d_name + l - 6, ".b.bak");
        if (!tmp && !bak) continue;
        snprintf(list[n], sizeof list[n], "%.*s", (int)(l - 4), e->d_name);
        bool seen = false;
        for (int i = 0; i < n; i++) seen = seen || !strcmp(list[i], list[n]);
        if (!seen) n++;
    }
    closedir(d);
    for (int i = 0; i < n; i++) {
        char p[700], t[710], b[710], r[710];
        if (snprintf(p, sizeof p, "%s/%s", dir, list[i]) >= (int)sizeof p) continue;
        snprintf(t, sizeof t, "%s.tmp", p); snprintf(b, sizeof b, "%s.bak", p); snprintf(r, sizeof r, "%s.rusak", p);
        const bool there = access(p, F_OK) == 0, fine = there && SvValid(p);
        if (access(t, F_OK) == 0) { // game mati saat menyimpan
            if (!fine && SvValid(t)) {
                if (there) rename(p, r);
                if (rename(t, p) == 0) { LOGI("S11 %s: penyimpanan yang terputus diselesaikan", list[i]); continue; }
            }
            unlink(t);
        }
        // slot yang tidak ada dibiarkan kosong: bisa jadi memang dihapus pemain
        if (!there || fine || !SvValid(b)) continue;
        // disalin ke .tmp dulu: kalau game mati lagi di sini, giliran berikutnya tinggal melanjutkan
        if (!SvCopy(b, t)) continue;
        rename(p, r);
        if (rename(t, p) == 0) LOGW("S11 %s rusak, dipulihkan dari cadangan (yang rusak: %s.rusak)", list[i], list[i]);
    }
    return true;
}
