// BK1: warga memakai bangku, halte bus, tiang bus, halte trem, dan kios koran. Tanpa alamat game, supaya bisa dijalankan juga di port Linux.
//
// Sistemnya (CPedAttractor) utuh di game: duduk lalu berdiri lagi, menunggu bus dan naik kalau ada yang berhenti, melihat-lihat.
// Yang kurang tiga: halte dan bangku besi tidak diberi titik pakai, arah datang ke bangku taman terbalik (warganya disuruh datang
// dari balik sandaran, jadi tidak pernah bisa duduk), dan orangnya jarang dimunculkan di sana.
//
// Disediakan pemakai: BkUsing (banyaknya warga yang sedang memakai titik), BkCrowd (warga di peta), BkPutOne (taruh satu orang), BkLeave (satu orang yang kehujanan pergi), TdFloor dan TdDry dari shelter_core.inc
enum { BK_SEAT = 1, BK_STOP = 2, BK_LOOK = 6 }; // jenis titik di game
typedef struct { int16_t model; uint8_t type, wish; float at[3], face[2], line[2]; } BkPoint; // face = arah menghadap, line = arah ke depan antrean
static const BkPoint kBkPoint[] = {
    // bustopm: terbuka ke -x (jalan), bangkunya di sisi +x
    {1257, BK_STOP, 40, {-0.45f, -1.45f, -0.30f}, {-1, 0}, {0, 1}},
    {1257, BK_STOP, 40, {-0.45f, 1.45f, -0.30f}, {-0.95f, -0.31f}, {0, -1}},
    {1257, BK_SEAT, 40, {-0.08f, -0.55f, -0.30f}, {-1, 0}, {-1, 0}},
    {1257, BK_SEAT, 40, {-0.08f, 0.55f, -0.30f}, {-1, 0}, {-1, 0}},
    // bussign1 dan tramstop_SF: berjajar dengan tiangnya, sejajar jalan
    {1229, BK_STOP, 40, {0.10f, -0.95f, -0.60f}, {-0.83f, -0.55f}, {0, 1}},
    {1229, BK_STOP, 40, {0.15f, 1.00f, -0.60f}, {-0.95f, -0.31f}, {0, -1}},
    {1375, BK_STOP, 40, {-0.10f, -0.95f, -0.65f}, {-0.83f, -0.55f}, {0, 1}},
    {1375, BK_STOP, 40, {-0.05f, 1.00f, -0.65f}, {-0.95f, -0.31f}, {0, -1}},
    // CJ_BLOCKER_BENCH: sandarannya di +y
    {1368, BK_SEAT, 60, {-0.60f, -0.66f, 0.10f}, {0, -1}, {0, -1}},
    {1368, BK_SEAT, 60, {0.60f, -0.66f, 0.10f}, {0, -1}, {0, -1}},
    // newstandnew3 dan newstandnew1: pintunya di +y. Kotak koran selalu berjejer lima, jadi cukup dua yang punya titik
    {1287, BK_LOOK, 100, {0.02f, 0.85f, 0.35f}, {0, -1}, {0, -1}},
    {1289, BK_LOOK, 100, {0.02f, 0.85f, 0.35f}, {0, -1}, {0, -1}},
};
enum { BK_POINTS = sizeof kBkPoint / sizeof *kBkPoint };
static int s_bkUse, s_bkMost = 6;

// orangnya tidak boleh kelihatan muncul, dan tidak boleh langsung dihapus lagi oleh game
static bool BkFar(float gap, bool seen) { return seen ? gap > 38 && gap < 62 : gap > 9 && gap < 34; }
// yang sedang jalan mendekati titik: ditolak kalau sudah banyak, supaya trotoarnya tidak kosong
static bool BkAllow(uint32_t now, int type) {
    static uint32_t look;
    if (s_bkUse >= s_bkMost + 2) return false;
    if (type != BK_LOOK) return true;
    if (now < look && look - now < 60000) return false; // kalau tidak, orangnya berkerumun dan bolak-balik antar kotak
    look = now + 9000;
    return true;
}
// tiang bus kadang dipasang miring terhadap jalannya: titik yang jatuh di aspal tidak dipakai
static bool BkGround(const float* at) { float z; return TdFloor(at[0], at[1], at[2] - 0.6f, &z); }
static void BkFrame(uint32_t now, bool raining, int hour, const float* eye) {
    static uint32_t next;
    if (now < next && next - now < 5000) return;
    next = now + 1100;
    s_bkUse = BkUsing();
    const int crowd = BkCrowd(), free = crowd - s_bkUse;
    s_bkMost = 1 + free / 3 > 6 ? 6 : 1 + free / 3; // paling banyak kira-kira seperempat dari semuanya
    if (hour < 6 || hour >= 22) s_bkMost = s_bkMost > 2 ? 2 : s_bkMost;
    if (raining && s_bkUse) BkLeave();
    if (raining || s_bkUse >= s_bkMost || crowd >= 30) return;
    BkPutOne(eye, hour >= 7 && hour < 21); // malam hari cuma yang menunggu bus
}
