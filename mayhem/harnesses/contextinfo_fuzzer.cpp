// glbinding::aux::ContextInfo over a fake driver: the GL_VERSION / GL_EXTENSIONS / GL_RENDERER /
// GL_VENDOR strings and the version/extension-count integers a driver returns are fuzz input.
#include <cstddef>
#include <cstdint>
#include <set>
#include <string>

#include <fuzzer/FuzzedDataProvider.h>

#include <glbinding/Version.h>
#include <glbinding-aux/ContextInfo.h>

#include "mock_gl.h"

using namespace glbinding;

extern "C" int LLVMFuzzerInitialize(int *, char ***) {
    mockgl::init();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size) {
    FuzzedDataProvider fdp(data, size);
    mockgl::Driver & d = mockgl::driver();  // fully overwritten below: no state carried between inputs

    d.major = fdp.ConsumeIntegral<int>();
    d.minor = fdp.ConsumeIntegral<int>();
    d.invalidEnum = fdp.ConsumeBool();
    // GL_NUM_EXTENSIONS is a count, so a conforming driver never reports it negative. (ContextInfo
    // casts it to GLuint and loops that many times, so a negative value is a ~4e9-iteration hang.)
    const auto numExtensions = fdp.ConsumeIntegralInRange<int>(0, 512);
    std::string version = fdp.ConsumeRandomLengthString(64);
    std::string renderer = fdp.ConsumeRandomLengthString(64);
    std::string vendor = fdp.ConsumeRandomLengthString(64);
    std::string extensions = fdp.ConsumeRemainingBytesAsString();

    // OpenGL spec (glGetString): GL_VERSION "begins with a version number of the form
    // major_number.minor_number", so a conforming driver never returns fewer than 3 characters.
    if (version.size() < 3) return -1;

    d.version = mockgl::dup(version);
    d.renderer = mockgl::dup(renderer);
    d.vendor = mockgl::dup(vendor);
    d.extensions = mockgl::dup(extensions);
    d.extList.clear();
    std::size_t start = 0;
    while (start <= extensions.size()) {
        const auto end = extensions.find(' ', start);
        const auto stop = end == std::string::npos ? extensions.size() : end;
        d.extList.push_back(mockgl::dup(extensions.substr(start, stop - start)));
        start = stop + 1;
    }
    d.numExtensions = numExtensions;

    const Version v = aux::ContextInfo::version();
    std::set<std::string> unknown;
    const auto known = aux::ContextInfo::extensions(unknown);
    aux::ContextInfo::supported(known);
    aux::ContextInfo::supported(v, false);
    aux::ContextInfo::renderer();
    aux::ContextInfo::vendor();
    return 0;
}
