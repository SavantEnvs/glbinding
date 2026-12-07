// Known-answer functional test for glbinding (mayhem/test.sh runs it). Upstream's own gtest suite
// needs a GLFW window/GL context, so this checks the context-free API against the GL registry:
// aux::Meta lookups both ways, types_to_string, ValidVersions and ContextInfo over a fake driver.
#include <iostream>
#include <set>
#include <sstream>
#include <string>

#include <glbinding/Version.h>
#include <glbinding/gl/gl.h>
#include <glbinding-aux/ContextInfo.h>
#include <glbinding-aux/Meta.h>
#include <glbinding-aux/ValidVersions.h>
#include <glbinding-aux/types_to_string.h>

#include "mock_gl.h"

using namespace glbinding;
using gl::operator<<;  // types_to_string declares its stream operators in namespace gl
using namespace gl;

static int passed = 0, failed = 0;
static void check(const char * name, bool ok) {
    std::cout << (ok ? "PASS " : "FAIL ") << name << std::endl;
    (ok ? passed : failed)++;
}
template <typename T> static std::string str(const T & v) { std::ostringstream o; o << v; return o.str(); }

int main() {
    check("getEnum GL_TEXTURE_2D", aux::Meta::getEnum("GL_TEXTURE_2D") == GL_TEXTURE_2D &&
                                   static_cast<unsigned>(GL_TEXTURE_2D) == 0x0DE1);
    check("getString GL_TEXTURE_2D", aux::Meta::getString(GL_TEXTURE_2D) == "GL_TEXTURE_2D");
    check("getEnum unknown", aux::Meta::getEnum("GL_NOT_A_REAL_ENUM") == static_cast<GLenum>(-1));
    check("getEnum short identifiers", aux::Meta::getEnum("") == static_cast<GLenum>(-1) &&
                                       aux::Meta::getEnum("G") == static_cast<GLenum>(-1) &&
                                       aux::Meta::getEnum("GL") == static_cast<GLenum>(-1));
    check("getBoolean GL_TRUE", aux::Meta::getBoolean("GL_TRUE") == GL_TRUE &&
                                aux::Meta::getString(GL_FALSE) == "GL_FALSE");
    check("getBitfield GL_COLOR_BUFFER_BIT", aux::Meta::getBitfield("GL_COLOR_BUFFER_BIT") == 0x4000);
    check("bitfield to string", str(ClearBufferMask::GL_COLOR_BUFFER_BIT | ClearBufferMask::GL_DEPTH_BUFFER_BIT) == "GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT" ||
                                str(ClearBufferMask::GL_COLOR_BUFFER_BIT | ClearBufferMask::GL_DEPTH_BUFFER_BIT) == "GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT");
    const auto ext = aux::Meta::getExtension("GL_ARB_multitexture");
    check("getExtension round trip", ext == GLextension::GL_ARB_multitexture &&
                                     aux::Meta::getString(ext) == "GL_ARB_multitexture" &&
                                     aux::Meta::getExtension("gl") == GLextension::UNKNOWN);
    const auto vers = aux::Meta::versions("glBegin");
    check("versions glBegin", vers.count(Version(1, 0)) == 1);
    check("extensions glActiveTextureARB", aux::Meta::extensions("glActiveTextureARB").count(GLextension::GL_ARB_multitexture) == 1);
    check("enum to string stream", str(GL_TRIANGLES).find("GL_TRIANGLES") != std::string::npos &&
                                   str(GL_TEXTURE_2D) == "GL_TEXTURE_2D");
    check("ValidVersions", aux::ValidVersions::isValid(Version(4, 6)) && !aux::ValidVersions::isValid(Version(2, 7)) &&
                           aux::ValidVersions::nearest(Version(3, 3)) == Version(3, 3));

    mockgl::init();
    mockgl::Driver & d = mockgl::driver();
    d.major = 0; d.minor = 0; d.invalidEnum = true;
    d.version = mockgl::dup("2.1 Mesa 23.0");
    d.extensions = mockgl::dup("GL_ARB_multitexture GL_FAKE_unknown_ext");
    d.renderer = mockgl::dup("FakeRenderer");
    d.vendor = mockgl::dup("FakeVendor");
    check("ContextInfo version from string", aux::ContextInfo::version() == Version(2, 1));
    std::set<std::string> unknown;
    const auto exts = aux::ContextInfo::extensions(unknown);
    check("ContextInfo extensions", exts.size() == 1 && exts.count(GLextension::GL_ARB_multitexture) == 1 &&
                                    unknown.count("GL_FAKE_unknown_ext") == 1);
    check("ContextInfo renderer/vendor", aux::ContextInfo::renderer() == "FakeRenderer" &&
                                         aux::ContextInfo::vendor() == "FakeVendor");
    d.major = 4; d.minor = 5; d.invalidEnum = false; d.numExtensions = 1;
    d.extList.clear(); d.extList.push_back(mockgl::dup("GL_ARB_multitexture"));
    check("ContextInfo version from ints", aux::ContextInfo::version() == Version(4, 5) &&
                                           aux::ContextInfo::extensions().count(GLextension::GL_ARB_multitexture) == 1);

    std::cout << "SELFTEST passed=" << passed << " failed=" << failed << std::endl;
    return failed ? 1 : 0;
}
