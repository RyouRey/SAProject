// rendertarget.h - render target dunia game (#7). libGTASA 2.10 (RWMBR/SDK/gl2toes2/EmuRenderTarget.cpp):
//   backTarget (RQRenderTarget*, global) = target alternatif tempat dunia digambar (emu_SetAltRenderTarget), lalu
//   CPostEffects menyalinnya ke layar. Objek ES2RenderTarget: FBO di +off (dibaca dari kode
//   RQ_Command_rqTargetSelect: "ldr w1, [xT, #off] ; mov w0, #GL_FRAMEBUFFER ; bl glBindFramebuffer"; 2.10: 0x20).
//   NoRenderTarget (bool) = dunia langsung ke layar.
// Tekstur warna & ukuran dibaca dari GL (lampiran FBO), bukan dari struct game.
#pragma once
#include <stdint.h>

namespace iris::game::rendertarget {

bool      Init();                    // simbol + offset FBO dari kode
uintptr_t Back();                    // thread game: objek backTarget sekarang (0 = tidak ada / NoRenderTarget)
unsigned  Framebuffer(uintptr_t rt); // thread render: FBO objek (0 = belum dibuat RenderQueue / offset tidak terbaca)
int       FramebufferOffset();       // -1 = pola kode tidak dikenali

// kode rqTargetSelect -> offset FBO. isBind(target) = BL ke glBindFramebuffer. -1 kalau tidak cocok.
int DecodeFramebufferOffset(const uint32_t* code, int n, uintptr_t pc, bool (*isBind)(uintptr_t target));
void SetOffsetForTest(int off);      // > 0: dipakai Init (program uji tidak punya kode rqTargetSelect)
void ResetForTest();

} // namespace iris::game::rendertarget
