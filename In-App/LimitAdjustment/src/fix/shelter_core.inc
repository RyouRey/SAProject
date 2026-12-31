// TD1: warga berteduh saat hujan. Bagian yang tidak tahu apa-apa soal alamat game, supaya bisa dijalankan juga di port Linux.
//
// Sistemnya sudah ada di game (CPedShelterAttractor + CTaskComplexWaitForDryWeather), tapi titik berteduhnya cuma ditaruh di
// 15 model bangunan kota kecil. Di sini tempatnya dicari dari bentuk bangunan: ada atap, jalannya kosong, bukan aspal, merapat ke
// dinding. Yang dipakai warganya tetap tugas asli game.
//
// Warganya datang dari tiga arah: yang sedang jalan-jalan lari ke tempat terdekat, dan yang tidak sedang terlihat (baru
// dimunculkan game, di belakang kamera, atau jauh) langsung ditaruh di sana. Itu saja masih kurang: saat hujan game mengurangi warganya, dan jarang ada yang kebetulan lewat
// dekat kanopi (v0.30). Jadi beberapa warga juga dimunculkan langsung di tempat teduh, dengan pemilih model dan pembuat warga asli game.
//
// Disediakan pemakai: TdLine, TdFree, TdPed, TdMax, TdBorn, TdAt, TdLives, TdBusy, TdScared, TdWalk, TdSeen, TdMove, TdSend, TdStop, TdKeep, TdNew, TdRnd, TdSay
enum { TD_MAX = 24, TD_PEDS = 1024, TD_TRIES = 12, TD_RINGS = 5, TD_ANGLES = 12, TD_SPOTS = 48 };
static const float kTdRing[TD_RINGS] = {2, 3.5f, 5.5f, 8, 11};

typedef struct { void* ped; float at[3]; uint32_t from, late; bool come; } TdSeat;
static TdSeat s_tdSeat[TD_MAX];
static struct { float at[3], face[2]; bool on; } s_tdSpot[TD_SPOTS]; // tempat teduh di sekitar CJ
static uint32_t s_tdAgain[TD_PEDS]; // kapan warga di slot ini boleh ditimbang lagi
static int s_tdBorn[TD_PEDS];       // tanda pengenal slot waktu terakhir dilihat
static struct { float feet[3]; int step, turn; bool on; } s_tdLook; // titik trotoar yang sedang diperiksa sekitarnya
static int s_tdNext, s_tdSent, s_tdPut;

static float TdGap2(const float* a, const float* b) { return (a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]); }
static bool TdDry(float x, float y, float z) { // ada atap 2 sampai 9 meter di atas lantai
    const float a[3] = {x, y, z + 0.8f}, b[3] = {x, y, z + 9};
    float hit[3];
    return TdLine(a, b, false, hit, NULL, NULL) && hit[2] - z > 2;
}
static bool TdFloor(float x, float y, float z, float* floor) { // lantai rata di ketinggian yang mirip, bukan aspal
    const float a[3] = {x, y, z + 1}, b[3] = {x, y, z - 1.5f};
    float hit[3], up[3];
    int surface;
    if (!TdLine(a, b, true, hit, up, &surface) || up[2] < 0.93f || (surface >= 1 && surface <= 3)) return false;
    *floor = hit[2];
    return true;
}
static bool TdWay(const float* from, const float* to, float floor) { // setinggi lutut dan dada, lantainya tidak putus
    for (int i = 0; i < 2; i++) {
        const float h = i ? 1.2f : 0.45f;
        const float a[3] = {from[0], from[1], from[2] + h}, b[3] = {to[0], to[1], to[2] + h};
        if (!TdFree(a, b)) return false;
    }
    const int n = 2 + (int)(sqrtf(TdGap2(from, to)) / 2.5f);
    for (int i = 1; i < n; i++) {
        const float t = (float)i / n;
        float z;
        if (!TdFloor(from[0] + (to[0] - from[0]) * t, from[1] + (to[1] - from[1]) * t, from[2] + (floor - from[2]) * t, &z)) return false;
    }
    return true;
}
static bool TdTaken(const float* at) { // sudah ada orangnya
    for (int i = 0; i < TD_MAX; i++) if (s_tdSeat[i].ped && TdGap2(s_tdSeat[i].at, at) < 1 && fabsf(s_tdSeat[i].at[2] - at[2]) < 2) return true;
    return false;
}
static bool TdKnown(const float* at) {
    for (int i = 0; i < TD_SPOTS; i++) if (s_tdSpot[i].on && TdGap2(s_tdSpot[i].at, at) < 1.2f * 1.2f && fabsf(s_tdSpot[i].at[2] - at[2]) < 2) return true;
    return false;
}
static int s_tdNo[7]; // kenapa titik ditolak: tanpa atap, lantai, tanpa dinding, sudah tercatat, atap tipis, sempit, jalannya terhalang
static bool TdNo(int why) { s_tdNo[why]++; return false; }
// feet = titik di trotoar. at = kaki di tempat teduh, face = arah menghadap
static bool TdSpot(const float* feet, float x, float y, float* at, float* face) {
    if (!TdDry(x, y, feet[2])) return TdNo(0);
    float z;
    if (!TdFloor(x, y, feet[2], &z) || !TdDry(x, y, z)) return TdNo(1);
    // dinding terdekat: berdiri membelakanginya
    float best = 3.5f, wall[2] = {0, 0}, out[2] = {0, 0};
    for (int i = 0; i < 8; i++) {
        const float r = i * 0.785398f, a[3] = {x, y, z + 1.1f}, b[3] = {x + cosf(r) * 3.5f, y + sinf(r) * 3.5f, z + 1.1f};
        float hit[3], n[3];
        if (!TdLine(a, b, true, hit, n, NULL)) continue;
        const float d = sqrtf(TdGap2(a, hit)), len = sqrtf(n[0] * n[0] + n[1] * n[1]);
        if (d >= best || len < 0.9f) continue;
        const float side = n[0] * (a[0] - hit[0]) + n[1] * (a[1] - hit[1]) < 0 ? -1 : 1; // segitiganya bisa terlihat dari belakang
        best = d; wall[0] = hit[0]; wall[1] = hit[1]; out[0] = side * n[0] / len; out[1] = side * n[1] / len;
    }
    if (best >= 3.5f) return TdNo(2); // di tengah ruang terbuka beratap: jalan layang, terowongan
    at[0] = wall[0] + out[0] * 0.45f; at[1] = wall[1] + out[1] * 0.45f; // mepet: banyak kanopi yang dangkal
    if (!TdFloor(at[0], at[1], z, &at[2]) || fabsf(at[2] - feet[2]) > 1 || TdKnown(at)) return TdNo(3);
    // atapnya harus menutup orangnya juga, bukan cuma sebaris bibir tembok
    static const float kSide[5] = {0, 0, 0, -0.45f, 0.45f}, kOut[5] = {0, 0.1f, 0.2f, 0.05f, 0.05f};
    for (int i = 0; i < 5; i++)
        if (!TdDry(at[0] - out[1] * kSide[i] + out[0] * kOut[i], at[1] + out[0] * kSide[i] + out[1] * kOut[i], at[2])) return TdNo(4);
    // tempat berdirinya lega dan depannya terbuka
    const float a[3] = {at[0], at[1], at[2] + 1.1f}, f[3] = {at[0] + out[0] * 1.4f, at[1] + out[1] * 1.4f, at[2] + 1.1f};
    if (!TdFree(a, f)) return TdNo(5);
    for (int i = -1; i < 2; i += 2) {
        const float s[3] = {at[0] - out[1] * 0.45f * i, at[1] + out[0] * 0.45f * i, at[2] + 1.1f};
        if (!TdFree(a, s)) return TdNo(5);
    }
    if (!TdWay(feet, at, at[2])) return TdNo(6);
    face[0] = out[0]; face[1] = out[1];
    return true;
}
static int TdSpots(void) { int n = 0; for (int i = 0; i < TD_SPOTS; i++) n += s_tdSpot[i].on; return n; }
static int TdCount(void) { int n = 0; for (int i = 0; i < TD_MAX; i++) n += s_tdSeat[i].ped != NULL; return n; }
static void TdWatch(uint32_t now) {
    for (int i = 0; i < TD_MAX; i++) {
        TdSeat* s = &s_tdSeat[i];
        if (!s->ped) continue;
        float at[3];
        if (now < s->from || !TdLives(s->ped) || !TdAt(s->ped, at)) { s->ped = NULL; continue; }
        const uint32_t age = now - s->from;
        if (age < 700) continue;
        if (!TdBusy(s->ped)) { TdKeep(s->ped, false); s->ped = NULL; continue; } // hujannya reda, atau ada hal lain yang lebih penting
        const bool here = TdGap2(at, s->at) < 1.6f * 1.6f;
        s->come |= here;
        // terhalang di jalan, atau sempat pergi karena kaget: tugasnya masih menunggu hujan, tapi tempatnya sudah salah
        if (!here && !TdScared(s->ped) && (s->come || age > s->late)) { TdStop(s->ped); TdKeep(s->ped, false); s->ped = NULL; }
    }
}
static void TdScout(const float* eye) { // mencatat tempat teduh di sepanjang trotoar sekitar CJ
    if (!s_tdLook.on) {
        // bergantian: di sekitar warga yang sedang jalan, lalu sembarang titik trotoar
        static bool turn;
        void* ped = NULL;
        const int max = TdMax() > TD_PEDS ? TD_PEDS : TdMax(), first = TdRnd(max);
        for (int i = 0; (turn && i < max) && !ped; i++) ped = TdPed((first + i) % max);
        turn = !turn;
        if (!(ped && TdAt(ped, s_tdLook.feet) && TdGap2(s_tdLook.feet, eye) < 60 * 60) && !TdWalk(eye, s_tdLook.feet)) return;
        s_tdLook.on = true; s_tdLook.step = 0; s_tdLook.turn = TdRnd(TD_ANGLES);
        return;
    }
    const int tries = TdSpots() < 32 ? TD_TRIES : 3; // sudah cukup banyak: pelan-pelan saja
    for (int k = 0; k < tries; k++) {
        const int n = s_tdLook.step++;
        if (n >= TD_RINGS * TD_ANGLES) { s_tdLook.on = false; return; }
        const float r = ((n % TD_ANGLES * 5 + s_tdLook.turn) % TD_ANGLES + 0.5f * (n / TD_ANGLES & 1)) * 0.5235988f, d = kTdRing[n / TD_ANGLES];
        float at[3], face[2];
        if (!TdSpot(s_tdLook.feet, s_tdLook.feet[0] + cosf(r) * d, s_tdLook.feet[1] + sinf(r) * d, at, face)) continue;
        int put = -1;
        float far = 0;
        for (int i = 0; i < TD_SPOTS && put < 0; i++) if (!s_tdSpot[i].on) put = i;
        for (int i = 0; i < TD_SPOTS && !(put >= 0 && !s_tdSpot[put].on); i++) if (TdGap2(s_tdSpot[i].at, eye) > far) { far = TdGap2(s_tdSpot[i].at, eye); put = i; }
        if (s_tdSpot[put].on && far <= TdGap2(at, eye)) return; // penuh, dan yang tercatat lebih dekat semua
        memcpy(s_tdSpot[put].at, at, sizeof at); memcpy(s_tdSpot[put].face, face, sizeof face); s_tdSpot[put].on = true;
        return;
    }
}
static bool TdSit(void* ped, int spot, bool there, uint32_t now) { // there = langsung di tempatnya
    for (int i = 0; i < TD_MAX; i++) {
        TdSeat* s = &s_tdSeat[i];
        if (s->ped) continue;
        float feet[3];
        if (!TdAt(ped, feet)) return false;
        if (there) TdMove(ped, s_tdSpot[spot].at);
        if (!TdSend(ped, s_tdSpot[spot].at, s_tdSpot[spot].face, there)) return false;
        s->ped = ped; memcpy(s->at, s_tdSpot[spot].at, sizeof s->at); s->from = now; s->come = there; s->late = 8000 + (uint32_t)(sqrtf(TdGap2(feet, s->at)) * 350);
        TdKeep(ped, true);
        s_tdSent++; s_tdPut += there;
        if (s_tdSent <= 3) TdSay(s->at, there ? 0 : sqrtf(TdGap2(feet, s->at))); // sisanya dirangkum
        return true;
    }
    return false;
}
static int TdFindSpot(const float* feet, const float* eye, bool hidden) {
    int best = -1, pick = 0;
    float near = 40 * 40;
    for (int i = 0; i < TD_SPOTS; i++) {
        if (!s_tdSpot[i].on || TdTaken(s_tdSpot[i].at)) continue;
        if (hidden) { // tidak boleh kelihatan muncul, dan tidak boleh langsung dihapus lagi oleh game
            const float d = TdGap2(s_tdSpot[i].at, eye);
            if (TdSeen(s_tdSpot[i].at) ? d < 38 * 38 || d > 62 * 62 : d < 7 * 7 || d > 36 * 36) continue;
            if (TdRnd(++pick) == 0) best = i;
        } else {
            const float d = TdGap2(s_tdSpot[i].at, feet);
            if (d < near && fabsf(s_tdSpot[i].at[2] - feet[2]) < 4) { near = d; best = i; }
        }
    }
    return best;
}
// dipanggil tiap frame. eye = tempat CJ
static void TdFrame(uint32_t now, bool raining, const float* eye) {
    static uint32_t watch;
    static bool was;
    static uint32_t report;
    if (now >= watch || watch - now > 1000) {
        watch = now + 250;
        TdWatch(now);
        for (int i = 0; i < TD_SPOTS; i++) if (s_tdSpot[i].on && TdGap2(s_tdSpot[i].at, eye) > 90 * 90) s_tdSpot[i].on = false;
    }
    if (!raining) { if (was) TdSay(NULL, 0); was = false; s_tdLook.on = false; s_tdSent = s_tdPut = 0; return; }
    int max = TdMax();
    if (max > TD_PEDS) max = TD_PEDS;
    if (max < 1) return;
    if (!was) { was = true; report = now + 20000; for (int i = 0; i < max; i++) { s_tdBorn[i] = TdBorn(i); s_tdAgain[i] = 0; } } // yang sudah ada bukan warga baru
    if (report && now >= report) { report = 0; int n = 0; for (int j = 0; j < max; j++) n += TdPed(j) != NULL; TdSay(NULL, (float)(n + 1)); }
    TdScout(eye);
    int seats = 0, walkers = -1;
    static uint32_t add;
    if (now >= add || add - now > 5000) { // paling banyak 10, dan lebih sedikit kalau yang jalan juga sedikit
        add = now + 600;
        int n = 0;
        for (int j = 0; j < max; j++) n += TdPed(j) != NULL;
        const int most = 5 + 2 * n < 10 ? 5 + 2 * n : 10, spot = TdCount() < most ? TdFindSpot(eye, eye, true) : -1;
        void* ped = spot >= 0 ? TdNew(s_tdSpot[spot].at) : NULL;
        if (ped && TdSit(ped, spot, true, now)) return;
    }
    for (int k = 0; k < 24; k++) {
        const int i = s_tdNext = (s_tdNext + 1) % max;
        void* ped = TdPed(i); // hanya warga yang sedang jalan-jalan
        const int id = TdBorn(i);
        const bool born = id != s_tdBorn[i];
        s_tdBorn[i] = id;
        if (born) s_tdAgain[i] = 0;
        float feet[3];
        if (!ped || (s_tdAgain[i] > now && s_tdAgain[i] - now < 90000) || !TdAt(ped, feet)) continue;
        if (walkers < 0) { walkers = 0; seats = TdCount(); for (int j = 0; j < max; j++) walkers += TdPed(j) != NULL; }
        // jalanan jangan sampai kosong: seperempatnya tetap menerobos hujan
        if (seats >= TD_MAX || (seats >= 3 && (seats + 1) * 4 > (seats + walkers) * 3)) { if (!born) return; continue; }
        if (TdRnd(100) < 15) { s_tdAgain[i] = now + 30000 + (uint32_t)TdRnd(30000); continue; } // yang tidak peduli hujan
        const float gap = TdGap2(feet, eye);
        const bool hidden = born || (TdSeen(feet) ? gap > 50 * 50 : gap > 7 * 7);
        int spot = TdFindSpot(feet, eye, hidden);
        const bool there = spot >= 0 && hidden;
        if (spot < 0 && hidden) spot = TdFindSpot(feet, eye, false);
        s_tdAgain[i] = now + 1500 + (uint32_t)TdRnd(1500);
        if (spot < 0) continue;
        if (!there && !TdWay(feet, s_tdSpot[spot].at, s_tdSpot[spot].at[2])) return;
        if (TdSit(ped, spot, there, now)) s_tdAgain[i] = now + 20000;
        return;
    }
}
