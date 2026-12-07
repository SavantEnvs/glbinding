// A fake OpenGL "driver" for glbinding: glbinding::initialize() resolves every GL entry point
// through a user callback, so the strings/ints a real driver would return can be supplied here.
// Only the four queries aux::ContextInfo uses are provided; every other entry point resolves to
// nullptr, exactly as a driver lacking that function would report.
#pragma once
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include <glbinding/glbinding.h>
#include <glbinding/gl/gl.h>

namespace mockgl {

struct Driver {
    int major = 0, minor = 0;
    bool invalidEnum = false;           // glGetError() after GL_MAJOR_VERSION query (pre-3.0 driver)
    int numExtensions = 0;              // GL_NUM_EXTENSIONS
    std::unique_ptr<char[]> version, extensions, renderer, vendor;  // exactly-sized, NUL-terminated
    std::vector<std::unique_ptr<char[]>> extList;                    // glGetStringi(GL_EXTENSIONS, i)
};

inline Driver & driver() { static Driver d; return d; }

inline std::unique_ptr<char[]> dup(const std::string & s) {
    std::unique_ptr<char[]> p(new char[s.size() + 1]);
    std::memcpy(p.get(), s.data(), s.size());
    p[s.size()] = '\0';
    return p;
}

inline const gl::GLubyte * stubGetString(gl::GLenum name) {
    Driver & d = driver();
    const char * r = nullptr;
    switch (name) {
    case gl::GL_VERSION: r = d.version.get(); break;
    case gl::GL_EXTENSIONS: r = d.extensions.get(); break;
    case gl::GL_RENDERER: r = d.renderer.get(); break;
    case gl::GL_VENDOR: r = d.vendor.get(); break;
    default: break;
    }
    return reinterpret_cast<const gl::GLubyte *>(r);
}

inline const gl::GLubyte * stubGetStringi(gl::GLenum name, gl::GLuint index) {
    Driver & d = driver();
    if (name != gl::GL_EXTENSIONS || index >= d.extList.size()) return nullptr;
    return reinterpret_cast<const gl::GLubyte *>(d.extList[index].get());
}

inline void stubGetIntegerv(gl::GLenum name, gl::GLint * out) {
    Driver & d = driver();
    switch (name) {
    case gl::GL_MAJOR_VERSION: *out = d.major; break;
    case gl::GL_MINOR_VERSION: *out = d.minor; break;
    case gl::GL_NUM_EXTENSIONS: *out = d.numExtensions; break;
    default: break;
    }
}

inline gl::GLenum stubGetError() {
    return driver().invalidEnum ? gl::GL_INVALID_ENUM : gl::GL_NO_ERROR;
}

inline glbinding::ProcAddress resolve(const char * name) {
    if (!std::strcmp(name, "glGetString")) return reinterpret_cast<glbinding::ProcAddress>(&stubGetString);
    if (!std::strcmp(name, "glGetStringi")) return reinterpret_cast<glbinding::ProcAddress>(&stubGetStringi);
    if (!std::strcmp(name, "glGetIntegerv")) return reinterpret_cast<glbinding::ProcAddress>(&stubGetIntegerv);
    if (!std::strcmp(name, "glGetError")) return reinterpret_cast<glbinding::ProcAddress>(&stubGetError);
    return nullptr;
}

inline void init() { glbinding::initialize(&resolve, true); }

}  // namespace mockgl
