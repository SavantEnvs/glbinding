// Identifier string -> value lookups in glbinding::aux::Meta. Mirrors tools/glisdeprecated/main.cpp,
// which passes argv straight into these calls; reaches Meta::alphabeticalGroupIndex (upstream fix
// db6b9375da: identifiers shorter than their "GL_"/"gl" prefix).
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <set>
#include <string>

#include <glbinding/AbstractFunction.h>
#include <glbinding/Binding.h>

#include <glbinding/Version.h>
#include <glbinding/gl/gl.h>
#include <glbinding-aux/Meta.h>
#include <glbinding-aux/types_to_string.h>

using namespace glbinding;
using gl::operator<<;  // types_to_string declares its stream operators in namespace gl

// Meta::versions(name) walks every version's full function set and compares each function's name
// with `name` (Meta.cpp), so for a string that names no GL function it is empty by construction. It
// costs ~0.1 s per call, so it is only called for real function names, read once from Binding.
static const std::set<std::string> & functionNames() {
    static const std::set<std::string> names = [] {
        std::set<std::string> n;
        for (const auto f : Binding::functions()) n.insert(f->name());
        return n;
    }();
    return names;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size) {
    const std::string identifier(reinterpret_cast<const char *>(data), size);

    const auto bitfieldValue = aux::Meta::getBitfield(identifier);
    const auto booleanValue = aux::Meta::getBoolean(identifier);
    const auto enumValue = aux::Meta::getEnum(identifier);
    const auto extensionValue = aux::Meta::getExtension(identifier);
    const auto inExtensions = aux::Meta::extensions(identifier);
    const auto inVersions = functionNames().count(identifier) ? aux::Meta::versions(identifier)
                                                              : std::set<Version>{};

    // Feed recognised values back through the reverse lookups, as glisdeprecated prints them.
    std::ostringstream out;
    out << bitfieldValue << booleanValue << enumValue << extensionValue;
    if (enumValue != static_cast<gl::GLenum>(-1)) {
        for (const auto & s : aux::Meta::getStrings(enumValue)) out << s;
    }
    if (extensionValue != gl::GLextension::UNKNOWN) {
        out << aux::Meta::getString(extensionValue) << aux::Meta::version(extensionValue).toString();
    }
    for (const auto e : inExtensions) out << aux::Meta::getString(e);
    for (const auto & v : inVersions) out << v.toString();
    return 0;
}
