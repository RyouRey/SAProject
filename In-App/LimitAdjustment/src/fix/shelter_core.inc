// TD1: warga berteduh saat hujan. Bagian yang tidak tahu apa-apa soal alamat game, supaya bisa dijalankan juga di port Linux.
//
// Sistemnya sudah ada di game (CPedShelterAttractor + CTaskComplexWaitForDryWeather), tapi titik berteduhnya cuma ditaruh di
// 15 model bangunan kota kecil. Di sini tempatnya dicari dari bentuk bangunan: ada atap, jalannya kosong, bukan aspal, merapat ke
// dinding. Yang dipakai warganya tetap tugas asli game.
//
// Disediakan pemakai: TdLine, TdFree, TdPed, TdMax, TdAt, TdLives, TdBusy, TdScared, TdSend, TdStop, TdRnd, TdSay
enum { TD_MAX = 24, TD_PEDS = 1024, TD_TRIES = 5, TD_RINGS = 7, TD_ANGLES = 12 };
static const float kTdRing[TD_RINGS] = {2, 3.5f, 5.5f, 7.5f, 10, 13, 16};

typedef struct { void* ped; float at[3], gap; uint32_t from; bool come; } TdSeat;
static TdSeat s_tdSeat[TD_MAX];
static uint32_t s_tdAgain[TD_PEDS]; // kapan warga di slot ini boleh ditimbang lagi
static struct { void* ped; int slot, step, turn; } s_tdLook; // yang sedang dicarikan tempat
static int s_tdNext, s_tdSent;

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
    for (int i = 1; i < 4; i++) {
        const float t = i / 4.0f;
        float z;
        if (!TdFloor(from[0] + (to[0] - from[0]) * t, from[1] + (to[1] - from[1]) * t, from[2] + (floor - from[2]) * t, &z)) return false;
    }
    return true;
}
static bool TdTaken(const float* at) {
    for (int i = 0; i < TD_MAX; i++) if (s_tdSeat[i].ped && TdGap2(s_tdSeat[i].at, at) < 1.1f * 1.1f && fabsf(s_tdSeat[i].at[2] - at[2]) < 2) return true;
    return false;
}
// feet = kaki warganya. at = kaki di tempat teduh, face = arah menghadap
static bool TdSpot(const float* feet, float x, float y, float* at, float* face) {
    if (!TdDry(x, y, feet[2])) return false;
    float z;
    if (!TdFloor(x, y, feet[2], &z) || !TdDry(x, y, z)) return false;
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
    if (best >= 3.5f) return false; // di tengah ruang terbuka beratap: jalan layang, terowongan
    at[0] = wall[0] + out[0] * 0.55f; at[1] = wall[1] + out[1] * 0.55f;
    if (!TdFloor(at[0], at[1], z, &at[2]) || fabsf(at[2] - feet[2]) > 1 || TdTaken(at)) return false;
    // atapnya harus menutup orangnya juga, bukan cuma sebaris bibir tembok
    for (int i = 0; i < 3; i++) {
        const float s = i * 0.45f - 0.45f;
        if (!TdDry(at[0] - out[1] * s + out[0] * 0.15f, at[1] + out[0] * s + out[1] * 0.15f, at[2])) return false;
    }
    // tempat berdirinya lega dan depannya terbuka
    const float a[3] = {at[0], at[1], at[2] + 1.1f}, f[3] = {at[0] + out[0] * 1.4f, at[1] + out[1] * 1.4f, at[2] + 1.1f};
    if (!TdFree(a, f)) return false;
    for (int i = -1; i < 2; i += 2) {
        const float s[3] = {at[0] - out[1] * 0.45f * i, at[1] + out[0] * 0.45f * i, at[2] + 1.1f};
        if (!TdFree(a, s)) return false;
    }
    if (!TdWay(feet, at, at[2])) return false;
    face[0] = out[0]; face[1] = out[1];
    return true;
}
static int TdCount(void) { int n = 0; for (int i = 0; i < TD_MAX; i++) n += s_tdSeat[i].ped != NULL; return n; }
static void TdWatch(uint32_t now) {
    for (int i = 0; i < TD_MAX; i++) {
        TdSeat* s = &s_tdSeat[i];
        if (!s->ped) continue;
        float at[3];
        if (now < s->from || !TdLives(s->ped) || !TdAt(s->ped, at)) { s->ped = NULL; continue; }
        const uint32_t age = now - s->from;
        if (age < 700) continue;
        if (!TdBusy(s->ped)) { s->ped = NULL; continue; } // hujannya reda, atau ada hal lain yang lebih penting
        const bool here = TdGap2(at, s->at) < 1.6f * 1.6f;
        s->come |= here;
        // terhalang di jalan, atau sempat pergi karena kaget: tugasnya masih menunggu hujan, tapi tempatnya sudah salah
        if (!here && !TdScared(s->ped) && (s->come || age > 14000)) { TdStop(s->ped); s->ped = NULL; }
    }
}
// dipanggil tiap frame. eye = tempat CJ
static void TdFrame(uint32_t now, bool raining, const float* eye) {
    static uint32_t watch;
    if (now >= watch || watch - now > 1000) { watch = now + 250; TdWatch(now); }
    if (!raining) { s_tdLook.ped = NULL; if (s_tdSent) TdSay(NULL, (float)s_tdSent); s_tdSent = 0; return; }
    int max = TdMax();
    if (max > TD_PEDS) max = TD_PEDS;
    if (max < 1) return;
    if (!s_tdLook.ped) {
        const int seats = TdCount();
        if (seats >= TD_MAX) return;
        for (int k = 0; k < 16; k++) {
            const int i = s_tdNext = (s_tdNext + 1) % max;
            void* ped = TdPed(i); // hanya warga yang sedang jalan-jalan
            float at[3];
            if (!ped || (s_tdAgain[i] > now && s_tdAgain[i] - now < 90000) || !TdAt(ped, at) || TdGap2(at, eye) > 70 * 70) continue;
            int walkers = 0; // jalanan jangan sampai kosong: sepertiganya tetap menerobos hujan
            for (int j = 0; j < max; j++) walkers += TdPed(j) != NULL;
            if ((seats + 1) * 3 > (seats + walkers) * 2) return;
            if (TdRnd(100) < 20) { s_tdAgain[i] = now + 40000 + (uint32_t)TdRnd(40000); continue; } // yang tidak peduli hujan
            s_tdLook.ped = ped; s_tdLook.slot = i; s_tdLook.step = 0; s_tdLook.turn = TdRnd(TD_ANGLES);
            break;
        }
        return;
    }
    void* ped = s_tdLook.ped;
    float feet[3], at[3], face[2];
    if (TdPed(s_tdLook.slot) != ped || !TdAt(ped, feet)) { s_tdLook.ped = NULL; return; }
    for (int k = 0; k < TD_TRIES; k++) {
        const int n = s_tdLook.step++;
        if (n >= TD_RINGS * TD_ANGLES) { // tidak ada tempat di sini: jalan terus, nanti dicari lagi
            s_tdAgain[s_tdLook.slot] = now + 5000 + (uint32_t)TdRnd(4000);
            s_tdLook.ped = NULL;
            return;
        }
        const float r = ((n % TD_ANGLES * 5 + s_tdLook.turn) % TD_ANGLES + 0.5f * (n / TD_ANGLES & 1)) * 0.5235988f, d = kTdRing[n / TD_ANGLES];
        if (!TdSpot(feet, feet[0] + cosf(r) * d, feet[1] + sinf(r) * d, at, face)) continue;
        s_tdAgain[s_tdLook.slot] = now + 20000;
        s_tdLook.ped = NULL;
        for (int i = 0; i < TD_MAX; i++) {
            if (s_tdSeat[i].ped) continue;
            if (!TdSend(ped, at, face)) return;
            TdSeat* s = &s_tdSeat[i];
            s->ped = ped; memcpy(s->at, at, sizeof at); s->from = now; s->come = false; s->gap = sqrtf(TdGap2(feet, at));
            s_tdSent++;
            if (s_tdSent <= 3) TdSay(at, s->gap); // sisanya dirangkum waktu reda
            return;
        }
        return;
    }
}
