// MP1: warga menelepon. Bagian yang tidak tahu apa-apa soal alamat game, supaya bisa dijalankan juga di port Linux.
//
// CTaskComplexUseMobilePhone lengkap di game (mengeluarkan HP, bicara, menyimpannya lagi) tapi hanya dipakai skrip misi.
// Di sini tugasnya dipasang di slot kedua (partial anim), jadi tugas utamanya tidak terganggu: warga menelepon sambil jalan,
// sambil berhenti, atau sambil berteduh, dan tetap langsung kabur kalau ada bahaya.
//
// Disediakan pemakai: MpPed, MpMax, MpBorn, MpAt, MpExists, MpAlive, MpScared, MpReady, MpStart, MpOn, MpStop, MpDrop, MpSay, MpSeen, MpRnd, MpNote
enum { MP_MAX = 6, MP_PEDS = 1024 };
typedef struct { void* ped; void* task; uint32_t from, until, say; int lines; bool stop; } MpCall;
static MpCall s_mpCall[MP_MAX];
static uint32_t s_mpAgain[MP_PEDS]; // kapan warga di slot ini boleh menelepon lagi
static int s_mpBorn[MP_PEDS];
static int s_mpTotal;

static bool MpMinor(int task) { // menghindari orang, mobil, benda, atau bangunan di trotoar: teleponnya jalan terus
    return task == 917 || task == 939 || task == 921 || task == 919 || (task >= 508 && task <= 510);
}
static float MpGap2(const float* a, const float* b) { return (a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]); }
static bool MpBusy(void* ped) { for (int i = 0; i < MP_MAX; i++) if (s_mpCall[i].ped == ped) return true; return false; }
static int MpCount(void) { int n = 0; for (int i = 0; i < MP_MAX; i++) n += s_mpCall[i].ped != NULL; return n; }
static void MpWatch(uint32_t now) {
    for (int i = 0; i < MP_MAX; i++) {
        MpCall* c = &s_mpCall[i];
        if (!c->ped) continue;
        if (now < c->from || !MpExists(c->ped) || !MpOn(c->ped, c->task)) { c->ped = NULL; continue; } // selesai sendiri, atau warganya sudah dihapus
        if (!MpAlive(c->ped) || MpScared(c->ped) || (c->stop && now > c->until + 5000)) { MpDrop(c->ped, c->task); c->ped = NULL; continue; }
        if (c->stop) continue;
        if (now >= c->until) { c->stop = true; MpSay(c->ped, 2); MpStop(c->ped, c->task); continue; }
        if (now >= c->say && c->until - now > 2500) { MpSay(c->ped, c->lines++ ? 1 : 0); c->say = now + 5000 + (uint32_t)MpRnd(6000); }
    }
}
// dipanggil tiap frame. eye = tempat CJ
static void MpFrame(uint32_t now, const float* eye) {
    static uint32_t watch, next;
    if (now < watch && watch - now < 1000) return;
    watch = now + 60;
    MpWatch(now);
    if (now < next && next - now < 20000) return;
    next = now + 1500 + (uint32_t)MpRnd(2500);
    const int max = MpMax() > MP_PEDS ? MP_PEDS : MpMax();
    void* pick = NULL;
    int slot = 0, able = 0, seen = 0;
    for (int i = 0; i < max; i++) {
        const int id = MpBorn(i);
        if (id != s_mpBorn[i]) { s_mpBorn[i] = id; s_mpAgain[i] = 0; }
        void* ped = MpPed(i);
        float at[3];
        if (!ped || MpBusy(ped) || !MpAt(ped, at)) continue;
        const float d = MpGap2(at, eye);
        if (d > 45 * 45) continue;
        able++;
        if (s_mpAgain[i] > now && s_mpAgain[i] - now < 200000) continue;
        if (!MpSeen(at)) continue; // yang di belakang kamera tidak perlu
        if (MpRnd(++seen) == 0) { pick = ped; slot = i; }
    }
    const int calls = MpCount(), most = able + calls < 3 ? 1 : 1 + (able + calls) / 4;
    if (!pick || calls >= MP_MAX || calls >= most || !MpReady()) return;
    for (int i = 0; i < MP_MAX; i++) {
        MpCall* c = &s_mpCall[i];
        if (c->ped) continue;
        const uint32_t long_ = 14000 + (uint32_t)MpRnd(22000);
        const bool stand = MpRnd(100) < 35;
        if (!(c->task = MpStart(pick, stand ? (int)long_ + 1500 : 0))) return;
        c->ped = pick; c->from = now; c->until = now + long_; c->say = now + 2500; c->lines = 0; c->stop = false;
        s_mpAgain[slot] = now + long_ + 45000 + (uint32_t)MpRnd(60000);
        if (++s_mpTotal <= 3) MpNote(pick, stand);
        return;
    }
}
