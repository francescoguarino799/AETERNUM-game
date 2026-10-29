#include "render/gl.hpp"

namespace aeternum::gl {

#define AETERNUM_GL_DEFINE(ret, name, ...) PFN_##name name = nullptr;
AETERNUM_GL_FUNCTIONS(AETERNUM_GL_DEFINE)
#undef AETERNUM_GL_DEFINE

std::string load(ProcLoader loader) {
    // void* -> function pointer is conditionally supported in C++ but valid on
    // every platform with OpenGL (POSIX dlsym and Win32 GetProcAddress rely on it).
#define AETERNUM_GL_LOAD(ret, name, ...)                                        \
    name = reinterpret_cast<PFN_##name>(loader("gl" #name));                    \
    if (name == nullptr) return "gl" #name;
    AETERNUM_GL_FUNCTIONS(AETERNUM_GL_LOAD)
#undef AETERNUM_GL_LOAD
    return {};
}

}  // namespace aeternum::gl
