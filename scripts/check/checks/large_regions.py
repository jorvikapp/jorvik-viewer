"""OpenSim regions larger than 256 m: their ground and their size.

Compiles the viewer's own patch_code.cpp and jvregionsize.cpp with small stand-ins for llcommon and runs
scripts/check/test_large_regions.cpp. Also holds the places a large region needs to stay connected to.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "large-regions"
STAGE = "source"
DESCRIPTION = "OpenSim regions larger than 256 m: ground patches and region size"
GUARDS = "Only water where a large region's land should be; a crash on a 1280 m region."

NEWVIEW = "indra/newview/"
SOURCES = ("indra/llmessage/patch_code.cpp", "indra/llmessage/patch_code.h", "indra/llmessage/patch_dct.h",
           "indra/llcommon/llbitpack.h", NEWVIEW + "jvregionsize.cpp", NEWVIEW + "jvregionsize.h",
           "scripts/check/test_large_regions.cpp")
STUBS = {
    "stdtypes.h": """#pragma once
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
typedef uint8_t U8; typedef int8_t S8; typedef uint16_t U16; typedef int16_t S16;
typedef uint32_t U32; typedef int32_t S32; typedef uint64_t U64; typedef int64_t S64; typedef float F32; typedef double F64;
template <class T> T llmax(T a, T b) { return a > b ? a : b; }
""",
    "llerror.h": """#pragma once
#include "stdtypes.h"
#define LL_ERRS(...) std::cerr
#define LL_WARNS(...) std::cerr
#define LL_INFOS(...) std::cerr
#define LL_ENDL std::endl
""",
    "linden_common.h": '#pragma once\n#include "llerror.h"\n',
    "llviewerprecompiledheaders.h": '#pragma once\n#include "llerror.h"\n',
    "llmath.h": "#pragma once\n",
    "v3math.h": "#pragma once\n",
    "indra_constants.h": '#pragma once\n#include "stdtypes.h"\nconstexpr U32 REGION_WIDTH_U32 = 256;\n',
    "llsd.h": """#pragma once
#include "stdtypes.h"
#include <map>
class LLSD
{
public:
    LLSD(int v = 0) : mValue((U64)(S64)v) {}
    static LLSD binary(U32 v) { LLSD s; s.mValue = v; s.mBinary = true; return s; }
    static LLSD handle(U64 v) { LLSD s; s.mValue = v; s.mBinary = true; return s; }
    LLSD& operator[](const std::string& k) { return mMap[k]; }
    LLSD& operator[](const char* k) { return mMap[k]; }
    LLSD& operator[](int i) { return mMap[std::to_string(i)]; }
    const LLSD& operator[](const char* k) const { return at(k); }
    const LLSD& operator[](int i) const { return at(std::to_string(i)); }
    bool has(const std::string& k) const { return mMap.count(k) != 0; }
    bool isBinary() const { return mBinary; }
    S32 asInteger() const { return mBinary ? 0 : (S32)mValue; }
    U64 mValue = 0;
private:
    const LLSD& at(const std::string& k) const { static const LLSD none; auto i = mMap.find(k); return i == mMap.end() ? none : i->second; }
    std::map<std::string, LLSD> mMap;
    bool mBinary = false;
};
""",
    "llsdutil.h": """#pragma once
#include "llsd.h"
inline U32 ll_U32_from_sd(const LLSD& sd) { return (U32)sd.mValue; }
inline U64 ll_U64_from_sd(const LLSD& sd) { return sd.mValue; }
""",
}
# file: what must stay in it
HOLDS = {
    "lleventpoll.cpp": "JVRegionSize::noteEvent(msg_name,",
    "llstartup.cpp": "JVRegionSize::note(gFirstSimHandle,",
    "llworld.cpp": "neighborp->getWidth() == width",
    "llvlmanager.cpp": "decompressDCTPatch(bit_pack, &goph, LARGE_LAND_LAYER_CODE == datap->mType)",
    "llsurface.cpp": "decode_patch_header(bitpack, &ph, b_large_patch)",
}


def run(ctx, result):
    for name, text in HOLDS.items():
        with open(ctx.path(NEWVIEW + name), encoding="utf-8") as f:
            if text not in f.read():
                result.fail(f"{name}: large regions need \"{text}\"")
                return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: large regions not run")
        return
    with tempfile.TemporaryDirectory() as tmp:
        for path in SOURCES:
            shutil.copy(ctx.path(path), tmp)
        for name, text in STUBS.items():
            with open(os.path.join(tmp, name), "w", encoding="utf-8") as f:
                f.write(text)
        exe = os.path.join(tmp, "test")
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "test_large_regions.cpp", "patch_code.cpp",
                            "jvregionsize.cpp", "-o", exe], cwd=tmp, capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    result.summary = "ground patches and region sizes pass"
