// caster.cpp - lihat caster.h
#include "core/caster.h"
#include "core/pass.h"
#include "core/shader.h"
#include "game/renderer.h"
#include "platform/gl.h"
#include "platform/log.h"
#include <string.h>

namespace iris::caster {

namespace {
struct UBO { float lightVP[16]; float params[4]; };
static_assert(sizeof(UBO) == 80, "CoreCaster std140 = mat4 + vec4");

bool     s_On;
unsigned s_Serial;
GLuint   s_Ubo;
UBO      s_Mirror;
unsigned s_Begins;

void Write(const UBO& u)
{
    s_Mirror = u;
    GLint prev = 0; gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prev);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, s_Ubo);
    gl.glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(UBO), &u);
    gl.glBindBufferBase(GL_UNIFORM_BUFFER, UBO_BINDING, s_Ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prev);
}
} // namespace

bool Init()
{
    if(s_On) return true;
    if(!game::renderer::Init()) { Log("[caster] RenderOneNonRoad / RwRenderStateSet game tidak ada -> tanpa pass caster"); return false; }
    s_On = true;
    pass::AddSync(RenderSync);
    shader::SetBinding(shader::BLOCK_CASTER, UBO_BINDING);
    Log("[caster] blok CoreCaster binding %d (pass peta kedalaman cahaya), culling paksa mati %s", UBO_BINDING,
        game::renderer::HaveNoCull() ? "ada" : "TIDAK ada");
    return true;
}

bool Available() { return s_On; }

void RenderSync(bool newContext)
{
    if(!s_On) return;
    unsigned serial = pass::ContextSerial();
    if(s_Ubo && s_Serial == serial && !newContext) return;
    s_Serial = serial;
    memset(&s_Mirror, 0, sizeof(s_Mirror));
    GLint prev = 0; gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prev);
    gl.glGenBuffers(1, &s_Ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, s_Ubo);
    gl.glBufferData(GL_UNIFORM_BUFFER, sizeof(UBO), &s_Mirror, GL_DYNAMIC_DRAW);
    gl.glBindBufferBase(GL_UNIFORM_BUFFER, UBO_BINDING, s_Ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prev);
}

bool Begin(const float lightVP[16])
{
    if(!s_On || !s_Ubo || s_Serial != pass::ContextSerial()) return false;
    UBO u; memcpy(u.lightVP, lightVP, sizeof(u.lightVP));
    u.params[0] = 1.0f; u.params[1] = u.params[2] = u.params[3] = 0.0f;
    Write(u);
    game::renderer::ForceNoCull(true);
    ++s_Begins;
    return true;
}

void End()
{
    if(!s_On || !s_Ubo || s_Serial != pass::ContextSerial()) return;
    UBO u = s_Mirror;
    u.params[0] = 0.0f;
    Write(u);
    game::renderer::ForceNoCull(false);
}

void GroupBegin(Group& g)
{
    static_assert(sizeof(g.saved) == sizeof(game::renderer::CasterStates), "state RW caster");
    game::renderer::CasterStatesSave((game::renderer::CasterStates*)g.saved);
    g.open = true;
}

void Draw(void* const* list, int n)
{
    game::renderer::CasterStatesApply();
    for(int i = 0; i < n; ++i) game::renderer::RenderEntity(list[i]);
}

void GroupEnd(Group& g)
{
    if(!g.open) return;
    game::renderer::CasterStatesRestore(*(const game::renderer::CasterStates*)g.saved);
    g.open = false;
}

void GetTestInfo(TestInfo* out)
{
    out->ubo = s_Ubo; memcpy(out->params, s_Mirror.params, sizeof(out->params));
    memcpy(out->vp, s_Mirror.lightVP, sizeof(out->vp)); out->begins = s_Begins;
}

void ResetForTest() { s_On = false; s_Serial = 0; s_Ubo = 0; memset(&s_Mirror, 0, sizeof(s_Mirror)); s_Begins = 0; }

} // namespace iris::caster
