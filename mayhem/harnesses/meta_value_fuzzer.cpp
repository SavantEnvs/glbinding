// Value -> string direction of glbinding::aux::Meta and the types_to_string stream operators
// (enums, booleans, extensions, every bitfield group, versions).
#include <cstddef>
#include <cstdint>
#include <sstream>

#include <fuzzer/FuzzedDataProvider.h>

#include <glbinding/Version.h>
#include <glbinding/gl/gl.h>
#include <glbinding-aux/Meta.h>
#include <glbinding-aux/ValidVersions.h>
#include <glbinding-aux/types_to_string.h>

using namespace glbinding;
using gl::operator<<;  // types_to_string declares its stream operators in namespace gl
using namespace gl;

template <typename T>
static void bits(FuzzedDataProvider & fdp, std::ostringstream & out) {
    const T value = static_cast<T>(fdp.ConsumeIntegral<uint32_t>());
    out << value << aux::Meta::getString(value);
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size) {
    FuzzedDataProvider fdp(data, size);
    std::ostringstream out;
    while (fdp.remaining_bytes() > 0) {
        switch (fdp.ConsumeIntegralInRange<int>(0, 26)) {
        case 0: {
            const auto e = static_cast<GLenum>(fdp.ConsumeIntegral<uint32_t>());
            out << e << aux::Meta::getString(e);
            for (const auto & s : aux::Meta::getStrings(e)) out << s;
            break;
        }
        case 1: {
            const auto b = static_cast<GLboolean>(fdp.ConsumeIntegral<uint8_t>());
            out << b << aux::Meta::getString(b);
            break;
        }
        case 2: {
            const auto x = static_cast<GLextension>(fdp.ConsumeIntegral<int32_t>());
            out << x << aux::Meta::getString(x) << aux::Meta::version(x).toString();
            out << aux::Meta::functions(x).size();
            break;
        }
        case 3: {
            const Version v(fdp.ConsumeIntegral<uint8_t>(), fdp.ConsumeIntegral<uint8_t>());
            out << v.toString() << aux::ValidVersions::isValid(v) << aux::ValidVersions::nearest(v).toString();
            out << aux::Meta::extensions(v).size() << aux::Meta::functions(v).size();
            break;
        }
        case 4: bits<AttribMask>(fdp, out); break;
        case 5: bits<BufferStorageMask>(fdp, out); break;
        case 6: bits<ClearBufferMask>(fdp, out); break;
        case 7: bits<ClientAttribMask>(fdp, out); break;
        case 8: bits<ContextFlagMask>(fdp, out); break;
        case 9: bits<ContextProfileMask>(fdp, out); break;
        case 10: bits<FfdMaskSGIX>(fdp, out); break;
        case 11: bits<FragmentShaderColorModMaskATI>(fdp, out); break;
        case 12: bits<FragmentShaderDestMaskATI>(fdp, out); break;
        case 13: bits<FragmentShaderDestModMaskATI>(fdp, out); break;
        case 14: bits<MapBufferAccessMask>(fdp, out); break;
        case 15: bits<MemoryBarrierMask>(fdp, out); break;
        case 16: bits<OcclusionQueryEventMaskAMD>(fdp, out); break;
        case 17: bits<PathFontStyle>(fdp, out); break;
        case 18: bits<PathMetricMask>(fdp, out); break;
        case 19: bits<PerformanceQueryCapsMaskINTEL>(fdp, out); break;
        case 20: bits<SyncObjectMask>(fdp, out); break;
        case 21: bits<TextureStorageMaskAMD>(fdp, out); break;
        case 22: bits<UnusedMask>(fdp, out); break;
        case 23: bits<UseProgramStageMask>(fdp, out); break;
        case 24: bits<VertexHintsMaskPGI>(fdp, out); break;
        default: {
            const auto e = static_cast<GLenum>(fdp.ConsumeIntegral<uint32_t>());
            out << aux::Meta::getString(e);
            break;
        }
        }
    }
    return 0;
}
