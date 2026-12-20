#include "gl46.h"

#include <windows.h>

#include <cstdio>

#define CHR3D_GL_DEFINE(ret, name, args) PFN_##name name = nullptr;
CHR3D_GL_FUNCTIONS(CHR3D_GL_DEFINE)
#undef CHR3D_GL_DEFINE

namespace {

HMODULE g_openglDll = nullptr;

void* resolve(const char* name) {
    // Entry points newer than OpenGL 1.1 live behind wglGetProcAddress; the
    // 1.0/1.1 core still has to come out of opengl32.dll itself.
    void* p = reinterpret_cast<void*>(wglGetProcAddress(name));
    if (p == nullptr || p == reinterpret_cast<void*>(1) || p == reinterpret_cast<void*>(2) ||
        p == reinterpret_cast<void*>(3) || p == reinterpret_cast<void*>(-1)) {
        if (!g_openglDll) g_openglDll = LoadLibraryA("opengl32.dll");
        p = g_openglDll ? reinterpret_cast<void*>(GetProcAddress(g_openglDll, name)) : nullptr;
    }
    return p;
}

void CHR3D_APIENTRY debugCallback(GLenum, GLenum, GLuint, GLenum severity, GLsizei, const GLchar* msg,
                            const void*) {
    const char* level = "info";
    if (severity == GL_DEBUG_SEVERITY_HIGH) level = "ERROR";
    else if (severity == GL_DEBUG_SEVERITY_MEDIUM) level = "warn";
    else if (severity == GL_DEBUG_SEVERITY_LOW) level = "note";
    std::fprintf(stderr, "[GL %s] %s\n", level, msg);
}

}  // namespace

namespace gl {

int loadFunctions() {
    int missing = 0;
#define CHR3D_GL_LOAD(ret, name, args)                   \
    name = reinterpret_cast<PFN_##name>(resolve(#name)); \
    if (!name) { std::fprintf(stderr, "[GL] missing entry point: %s\n", #name); ++missing; }
    CHR3D_GL_FUNCTIONS(CHR3D_GL_LOAD)
#undef CHR3D_GL_LOAD
    return missing;
}

void enableDebugOutput() {
    if (!glDebugMessageCallback) return;
    glEnable(GL_DEBUG_OUTPUT);
    glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    glDebugMessageCallback(&debugCallback, nullptr);
    if (glDebugMessageControl) {
        // Everything except the chatty notification stream.
        glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DEBUG_SEVERITY_NOTIFICATION,
                              0, nullptr, GL_FALSE);
    }
}

const char* errorString(GLenum err) {
    switch (err) {
        case 0:      return "GL_NO_ERROR";
        case 0x0500: return "GL_INVALID_ENUM";
        case 0x0501: return "GL_INVALID_VALUE";
        case 0x0502: return "GL_INVALID_OPERATION";
        case 0x0503: return "GL_STACK_OVERFLOW";
        case 0x0504: return "GL_STACK_UNDERFLOW";
        case 0x0505: return "GL_OUT_OF_MEMORY";
        case 0x0506: return "GL_INVALID_FRAMEBUFFER_OPERATION";
        default:     return "GL_UNKNOWN_ERROR";
    }
}

}  // namespace gl
