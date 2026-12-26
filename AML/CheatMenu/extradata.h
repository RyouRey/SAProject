// CheatMenu 1.3 - nama-nama untuk menu tambahan (dipakai ui.cpp & extra.cpp).
#pragma once

// Pakaian: bagian tubuh (urutan = nilai C_CLOTHPART). Tipe pakaian game: 0 baju, 1 rambut, 2 celana, 3 sepatu,
// 4-12 tato, 13 kalung, 14 jam, 15 kacamata, 16 topi, 17 kostum.
static const char* const kClothPartNames[] = { "Baju", "Celana", "Sepatu", "Kalung", "Jam tangan", "Kacamata", "Topi",
                                               "Kostum", "Rambut", "Tato" };
enum { CLOTH_PART_COUNT = (int)(sizeof(kClothPartNames) / sizeof(kClothPartNames[0])) };

// Tuning: jenis mod dari GET_VEHICLE_MOD_TYPE (urutan enum skrip game)
static const char* const kModTypeNames[17] = { "Kap mesin", "Ventilasi kap", "Spoiler", "Sideskirt", "Bullbar depan",
    "Bullbar belakang", "Lampu depan", "Atap", "Nitro", "Hidrolik", "Stereo", "Sasis", "Velg", "Knalpot",
    "Bumper depan", "Bumper belakang", "Lain-lain" };

// Gaya jalan: nama grup animasi game (animgrp.dat) + label
static const char* const kWalkGroups[] = { "player", "man", "shuffle", "oldman", "gang1", "gang2", "oldfatman",
    "fatman", "jogger", "drunkman", "blindman", "swat", "woman", "shopping", "busywoman", "sexywoman", "pro",
    "oldwoman", "fatwoman", "jogwoman", "oldfatwoman", "skate" };
static const char* const kWalkNames[] = { "Normal (CJ)", "Pria", "Menyeret kaki", "Kakek", "Geng 1", "Geng 2",
    "Kakek gemuk", "Pria gemuk", "Jogging", "Mabuk", "Tunanetra", "SWAT", "Wanita", "Belanja", "Wanita sibuk",
    "Wanita seksi", "Wanita genit", "Nenek", "Wanita gemuk", "Wanita jogging", "Nenek gemuk", "Skater" };
enum { WALK_COUNT = (int)(sizeof(kWalkGroups) / sizeof(kWalkGroups[0])) };

// Gaya bertarung (GIVE_MELEE_ATTACK_TO_CHAR: gaya, semua gerakan)
static const char* const kFightNames[] = { "Normal", "Tinju", "Kung fu", "Kickboxing", "Jalanan (tangkap & tendang)",
                                           "Siku" };
static const int kFightVals[] = { 4, 5, 6, 7, 15, 16 };

// Statistik: nomor stat game + label. Nilai: 0, 250, 500, 750, 1000 (darah maks: 569 - 1000)
static const char* const kStatNames[] = { "Stamina", "Otot", "Lemak", "Darah maksimal", "Daya tarik", "Respek",
    "Kapasitas paru", "Skill pistol", "Skill pistol peredam", "Skill Desert Eagle", "Skill shotgun",
    "Skill sawn-off", "Skill combat shotgun", "Skill Uzi/Tec-9", "Skill MP5", "Skill AK-47", "Skill M4",
    "Skill sniper", "Skill menyetir", "Skill motor", "Skill sepeda", "Skill terbang", "Skill judi" };
static const int kStatIds[] = { 22, 23, 21, 24, 25, 68, 225, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 160, 229, 230,
                                223, 81 };
enum { STAT_COUNT = (int)(sizeof(kStatIds) / sizeof(kStatIds[0])) };
static inline float StatLevelValue(int stat, int lvl) { return stat == 24 ? 569.0f + lvl * (1000.0f - 569.0f) / 4.0f : lvl * 250.0f; }
