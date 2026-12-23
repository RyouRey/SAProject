# Fitur yang ada di GTA SA Android 2.10 tapi tidak dijalankan

Cara mencari: fungsi yang dipanggil di PC tapi tidak di Android, setelan/variabel yang dibaca tapi tidak pernah diisi (atau sebaliknya), fungsi yang isinya dikosongkan, dan data OBB yang tidak pernah dibaca.

## Sudah diaktifkan (FixPatch)
| Fitur | Versi |
|---|---|
| Mode foto | v1.70, v1.71 (PM1) |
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
| Gelombang panas, riak bawah air | `CPostEffects::Render` (jalur PC) | menyalin layar cara PC, harus ditulis ulang untuk Android | besar (dilewati) |
| Bintik film saat hujan, kacamata malam, dan inframerah | setelan skrip dan kekuatan hujan | `CPostEffects::Grain` kosong (1 instruksi), gambarnya ditulis ulang | kecil |

## Kode utuh yang tidak pernah dipanggil
Dicari dengan peta pemanggil seluruh `libGTASA.so`: 17.088 fungsi, 4.797 tidak pernah dicapai. Sebagian besar pustaka (gambar, suara, zlib), menu PC lama, dan fungsi yang isinya sudah disalin ke pemanggilnya. Setelah itu disaring, yang berguna untuk game:

| Fitur | Fungsi | PC | Yang kurang | Ukuran |
|---|---|---|---|---|
| Jejak ayunan tongkat bisbol, tongkat golf, katana | `CSpecialFX::AddWeaponStreak` | tidak dipakai | panggil saat senjata diayun | kecil |
| Isi mobil ikut bereaksi saat ditodong | `CEventGunAimedAt::AddGunAimedAtEventToVehicleOccupants` | tidak ada di gta-reversed | pemicu saat membidik mobil | kecil-sedang |
| Perintah kumpul untuk anggota geng | `CPedGroup::PlayerGaveCommand_Gather`, `CFormation::GenerateGatherDestinations*` | tidak dipakai | tombol | sedang |
| Mobil jalan sendiri | `CCarCtrl::SteerPlayerWhilstCruising`, `PickNextNodeForPlayer` | tidak ada di gta-reversed | tombol, awal rute, cara berhenti | sedang-besar |
| Polisi menghentikan pejalan kaki | `CTaskComplexPresentIDToCop` (menghadap polisi, angkat tangan 3 detik) | tidak ada di gta-reversed | pemicu dan tugas untuk polisinya | sedang |
| Mayat di depan mobil (kecelakaan) | `CPopulation::AddDeadPedInFrontOfCar` | tidak dipakai | pemicu | sedang |
| Kelompok orang mengobrol di mal | `CPopulation::PlaceMallPedsAsStationaryGroup` | tidak dipakai | pemicu | kecil |
| Menu cheat dan lompat misi bawaan pengembang | `CCheat::ProcessCheatMenu` | - | pemicu; lompat misi bisa merusak save | sedang |

Tidak sepadan: telepon umum (`CPhoneInfo`, sisa GTA III), spanduk bergoyang (`ModifyMatrixForBannerInWind`), tombol irama dan hidrolik versi lama (`CWidgetRegionRhythmSelect`, `CWidgetRegionHydraulics`), pencari jalan `CPedPath`, layar ganti kulit, `FillVehicleWithPeds` (alat uji), pewarna lampu warna-warni (`SetFlashyColours`). Tornado hanya menyisakan variabel (`CWeather::TwisterPos`), kodenya tidak ada.

## Tidak bisa / tidak sepadan
| Fitur | Alasan |
|---|---|
| Sampah kertas beterbangan (`CRubbish`), derek (`CCranes`), jembatan (`CBridge`) | isinya sudah kosong, di PC juga |
| Rekam ulang di game (`CReplay`) | `CWidgetReplay` hanya perekam layar iOS |
| Spanduk pesawat, kapal di cakrawala, bola pantai | isinya sudah kosong (spanduk pesawat di PC juga) |

## Data OBB
Sudah disisir: berkas data, tekstur `txd`/`mobile`/`menu`, model, dan animasi di `gta3.img`. Selain `playerhi`, `plants.dat`, dan `txgrass*` (sudah dipakai), tidak ada fitur yang tersembunyi. Yang tidak disebut kode hanya sisa kosong, misalnya animasi daerah peta dan `player_dvbys.ifp`.
