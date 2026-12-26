// gl.cpp - pemuat fungsi GL (lihat gl.h)
#include "platform/gl.h"
#include "platform/log.h"
#include <dlfcn.h>

namespace iris {

GLApi gl;

namespace {
bool s_Ready = false;

void* OpenFirst(const char* const* names)
{
    for(int i = 0; names[i]; ++i)
        if(void* h = dlopen(names[i], RTLD_NOW)) return h;
    return nullptr;
}
}

bool GLLoad()
{
    if(s_Ready) return true;
    static const char* const kGL[]  = { "libGLESv3.so", "libGLESv2.so", "libGLESv2.so.2", nullptr };
    static const char* const kEGL[] = { "libEGL.so", "libEGL.so.1", nullptr };
    void* g = OpenFirst(kGL);
    void* e = OpenFirst(kEGL);
    if(!g || !e) { Log("[gl] libGLES/libEGL tidak terbuka"); return false; }
    int missing = 0;
#define IRIS_GL_LOAD(r, n, a) *(void**)&gl.n = dlsym(g, #n); if(!gl.n) { Log("[gl] fungsi tidak ada: %s", #n); ++missing; }
    IRIS_GL_FUNCS(IRIS_GL_LOAD)
#undef IRIS_GL_LOAD
    *(void**)&gl.eglGetCurrentContext = dlsym(e, "eglGetCurrentContext");
    if(!gl.eglGetCurrentContext) { Log("[gl] fungsi tidak ada: eglGetCurrentContext"); ++missing; }
    s_Ready = missing == 0;
    return s_Ready;
}

bool GLReady() { return s_Ready; }

} // namespace iris
