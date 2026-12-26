// entity.h - data entitas & model game: jenis, model, posisi, flag IDE, object.dat, batas tabrakan,
// cahaya dari tabrakan. Semua dari data game (struktur DWARF libGTASA 2.10, fungsi game, tabel game).
#pragma once
#include <stdint.h>

namespace iris::game::entity {

enum Type { NOTHING = 0, BUILDING = 1, VEHICLE = 2, PED = 3, OBJECT = 4, DUMMY = 5, NOTINPOOLS = 6 };

// flag atomik IDE (CAtomicModelInfo, AtomicModelInfo.h)
enum Special { SP_NONE = 0, SP_TREE = 1, SP_PALMTREE = 2, SP_CODEGLASS = 4, SP_ARTISTGLASS = 5, SP_TAG = 6,
               SP_GARAGEDOOR = 7, SP_CRANE = 9, SP_DISPLAY_WET_ONLY = 10, SP_NO_COVER = 11 };

// respons tabrakan khusus object.dat (CObjectInfo::m_nCollisionSpecial, Object.h)
enum ColSpecial { COL_DEFAULT = 0, COL_LAMPPOST = 1, COL_SMALLBOX = 2, COL_BIGBOX = 3, COL_FENCE = 4 };

bool Init();                                      // setelah game::Open(); false kalau tabel model tidak ada

int  TypeOf(const void* e);                       // Type, -1 kalau e tidak terbaca
int  ModelIndex(const void* e);                   // -1 kalau tidak terbaca
bool Position(const void* e, float out[3]);       // matriks kalau ada, kalau tidak CSimpleTransform
bool ForwardXY(const void* e, float out[2]);      // arah depan (matriks), false kalau tanpa matriks
// sumbu dunia entitas: R kolom kanan (0..2), depan (3..5), atas (6..8) & posisi. Tanpa matriks: CSimpleTransform
// (posisi + heading, putaran sumbu z)
bool Transform(const void* e, float R[9], float P[3]);

const void* ModelInfo(int mi);                    // CModelInfo::ms_modelInfoPtrs[mi], nullptr kalau kosong
bool     ModelName(int mi, char out[24]);
uint16_t ModelFlags(int mi);                      // CBaseModelInfo::m_flags
int      Num2dEffects(int mi);
// C2dEffect ke-i (CBaseModelInfo::Get2dEffect): posisi 0x00, jenis 0x0C (0 = lampu), warna 0x10, jarak LOD 0x14,
// jangkauan 0x18, ukuran corona 0x1C, flag 0x24 (0x800 = satu arah), pantulan 0x27, lens flare 0x28, arah int8
// 0x2B..0x2D, tekstur corona 0x30 (dicek dari disassembly ProcessLightsForEntity 2.10)
uint8_t* Effect2d(int mi, int i);
int      AtomicSpecial(int mi);                   // Special, -1 kalau bukan model atomik
bool     IsAnyTree(int mi);                       // pohon / palem (IDE)
bool     IsGlass(int mi);                         // kaca kode / kaca artis (IDE)
int      CollisionSpecial(int mi);                // ColSpecial, -1 kalau model tidak punya data object.dat
bool     IsLampPost(int mi);                      // object.dat "lamppost" | bIsLampPost | lampu lalu lintas

// batas tabrakan: kotak (ruang model) & bola (pusat dunia lewat CEntity::GetBoundCentre)
bool BoundBox(int mi, float mn[3], float mx[3]);
bool BoundSphere(const void* e, float centre[3], float* radius);
// sama, tanpa pemeriksaan alamat: hanya untuk pointer dari daftar game sendiri (game/scene, ratusan per frame).
// false kalau fungsi tidak ada atau jari-jari/pusat tidak masuk akal
bool BoundSphereFast(const void* e, float centre[3], float* radius);

// CPhysical::m_lightingFromCollision (cahaya panggang dari tabrakan di bawah entitas; ped/kendaraan/objek).
// Offset field dibaca dari instruksi pertama CPhysical::GetLightingFromCol. -1 kalau bukan CPhysical/tidak ada.
float LightingFromCollision(const void* e);
int   LightingOffset();                           // offset yang dipakai, -1 kalau tidak diketahui
int   DecodeLightingOffset(const uint32_t* code, int n);   // dari kode ARM64 GetLightingFromCol (uji)
void  SetLightingOffsetForTest(int off);

} // namespace iris::game::entity
