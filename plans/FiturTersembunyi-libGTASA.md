# Fitur yang ada di GTA SA Android 2.10 tapi tidak dijalankan

Cara mencari: fungsi yang dipanggil di PC tapi tidak di Android, setelan/variabel yang dibaca tapi tidak pernah diisi (atau sebaliknya), fungsi yang isinya dikosongkan, dan data OBB yang tidak pernah dibaca.

## Sudah diaktifkan (FixPatch)
| Fitur | Versi |
|---|---|
| Bidikan menempel, gempa | v1.69 (MG1, QK1) |
| Blur saat ngebut & nitro, titik laser merah | v1.68 (SB1, LZ1) |
| Rumput 3D | v1.67 (RG1) |
| Kabut air, kabut San Fierro, awan tebal | v1.66 (PF1-PF3) |
| Getar HP | v1.66 (VB1) |
| Tekstur CJ `playerhi` | v1.65 (HD1) |
| Good Citizen Bonus, tangga Firela, fase bulan | v1.63 |

## Bisa diaktifkan
| Fitur | Yang masih ada | Yang kurang | Ukuran |
|---|---|---|---|
| Mode foto | `MS_DebugCam` menghilangkan HUD & warna pause | tidak ada di menu | sedang |
| Gelombang panas, riak bawah air | `CPostEffects::Render` (jalur PC) | menyalin layar cara PC, harus ditulis ulang untuk Android | besar |

## Tidak bisa / tidak sepadan
| Fitur | Alasan |
|---|---|
| Sampah kertas beterbangan (`CRubbish`), derek (`CCranes`), jembatan (`CBridge`) | isinya sudah kosong |
| Rekam ulang di game (`CReplay`) | `CWidgetReplay` hanya perekam layar iOS |
| Spanduk pesawat, kapal di cakrawala, bola pantai | isinya sudah kosong |

## Data OBB
Sudah disisir: berkas data, tekstur `txd`/`mobile`/`menu`, model, dan animasi di `gta3.img`. Selain `playerhi`, `plants.dat`, dan `txgrass*` (sudah dipakai), tidak ada fitur yang tersembunyi. Yang tidak disebut kode hanya sisa kosong, misalnya animasi daerah peta dan `player_dvbys.ifp`.
