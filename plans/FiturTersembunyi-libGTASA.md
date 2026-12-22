# Fitur yang ada di GTA SA Android 2.10 tapi tidak dijalankan

Cara mencari: fungsi yang dipanggil di PC tapi tidak di Android, setelan/variabel yang dibaca tapi tidak pernah diisi (atau sebaliknya), fungsi yang isinya dikosongkan, dan data OBB yang tidak pernah dibaca.

## Sudah diaktifkan (FixPatch)
| Fitur | Versi |
|---|---|
| Kabut air, kabut San Fierro, awan tebal | v1.66 (PF1-PF3) |
| Getar HP | v1.66 (VB1) |
| Tekstur CJ `playerhi` | v1.65 (HD1) |
| Good Citizen Bonus, tangga Firela, fase bulan | v1.63 |

## Bisa diaktifkan
| Fitur | Yang masih ada | Yang kurang | Ukuran |
|---|---|---|---|
| Rumput 3D | pencari segitiga tanah, angin, warna siang/malam, `plants.dat`, tekstur `txgrass0_0`..`txgrass1_3` di texdb `txd` | pembaca `plants.dat`, `CPlantMgr::Render`, model rumputnya | besar |
| Blur | shader blur dan `emu_SetAltBlurAmt` (hanya di Visual Effects paling tinggi) | nilainya selalu 0, dipakai cuma saat pause | kecil |
| Bidik bebas menempel sedikit ke target | `m_pEntMagnetizeTarget` | `CPed::UseFreeAimMagnetize` selalu "tidak" | kecil |
| Titik laser merah saat membidik | `CWeapon::LaserScopeDot` utuh (menembakkan garis dan memasang cahaya merah di titik kena) | tidak ada yang memanggilnya | kecil |
| Gempa | mobil dan ped sudah bergoyang mengikuti `CWeather::Earthquake` | tidak ada yang mengisinya | kecil |
| Mode foto | `MS_DebugCam` menghilangkan HUD & warna pause | tidak ada di menu | sedang |
| Gelombang panas, riak bawah air, garis kecepatan | `CPostEffects::Render` (jalur PC) | menyalin layar cara PC, harus ditulis ulang untuk Android | besar |

## Tidak bisa / tidak sepadan
| Fitur | Alasan |
|---|---|
| Sampah kertas beterbangan (`CRubbish`), derek (`CCranes`), jembatan (`CBridge`) | isinya sudah kosong |
| Rekam ulang di game (`CReplay`) | `CWidgetReplay` hanya perekam layar iOS |
| Spanduk pesawat, kapal di cakrawala, bola pantai | isinya sudah kosong |
