// rain.h - riak tetes hujan di permukaan air (WATER.md): bagian dari feature/water, thread render
//   tiap tetes digambar sekali ke petak 2 m yang berulang (lapis 1 peta dinamis), jadi biayanya tidak tergantung luas air di layar
#pragma once
namespace iris::water::rain {

void Init(float mss);                                             // amplitudo untuk rata-rata kuadrat kemiringan mss saat hujan penuh
bool Render(unsigned contextSerial, unsigned fbo, float seconds, float rain);
void ResetForTest();

} // namespace iris::water::rain
