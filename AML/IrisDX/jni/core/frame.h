// frame.h - urutan pekerjaan IrisDX per frame. Satu-satunya penerima event game (game/events) dan perintah
// RenderQueue (game/rq). Modul mendaftar handler lewat On/OnRender; URUTAN DAFTAR = URUTAN JALAN, dan urutan
// daftar ditentukan app/modules.cpp.
#pragma once
#include "game/events.h"

namespace iris::frame {

typedef void (*GameFn)(const game::events::Info& info, void* user);
void On(int gameEvent, GameFn fn, void* user = nullptr);

enum RenderEvent { BEFORE_SWAP, AFTER_SWAP, RENDER_EVENT_COUNT };
typedef void (*RenderFn)(void* user);
void OnRender(int renderEvent, RenderFn fn, void* user = nullptr);

// pasang game/events + game/rq.
bool Init();

// ---- uji
void ResetForTest();
void DispatchForTest(const game::events::Info& info);
void RenderForTest(int renderEvent);

} // namespace iris::frame
