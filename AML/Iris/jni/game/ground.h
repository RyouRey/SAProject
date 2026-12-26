// ground.h - tinggi dasar dari model tabrakan game (CWorld::FindGroundZFor3DCoord: bangunan & tanah saja, tanpa kendaraan / ped).
// Hanya thread game, di luar pemindaian dunia (fungsi ini menaikkan kode pindai CWorld).
#pragma once

namespace iris::game::ground {

bool Init();                                                 // false kalau simbol tidak ada
// permukaan pertama di bawah (x, y, zTop). false = tidak ada tabrakan di bawah titik itu (belum dimuat / memang kosong)
bool Below(float x, float y, float zTop, float* z);

} // namespace iris::game::ground
