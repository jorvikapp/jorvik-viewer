// OpenSim regions larger than 256 m (run by checks/large_regions.py): the ground's patch headers,
// packed as OpenSim packs them, and the region sizes from the event queue. llcommon is stubbed.
#include "linden_common.h"
#include "llbitpack.h"
#include "patch_dct.h"
#include "patch_code.h"
#include "jvregionsize.h"
#include "llsd.h"

#include <cstdio>

static int failures = 0;
#define CHECK(x) do { if (!(x)) { ++failures; std::printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

static void header(bool large, U32 x, U32 y)
{
    U8 buf[64] = {};
    LLBitPack out(buf, 64);
    U16 stride = 264, range = 7;
    U8 size = 16, type = large ? 'M' : 'L', quant = 0x86, end = END_OF_PATCHES;
    F32 dc = 21.5f;
    out.bitPack((U8*)&stride, 16);
    out.bitPack(&size, 8);
    out.bitPack(&type, 8);
    out.bitPack(&quant, 8);
    out.bitPack((U8*)&dc, 32);
    out.bitPack((U8*)&range, 16);
    U32 ids = large ? (x << 16) | y : (x << 5) | y;
    out.bitPack((U8*)&ids, large ? 32 : 10);
    out.bitPack(&end, 8);
    out.flushBitPack();

    LLBitPack in(buf, 64);
    LLGroupHeader group;
    LLPatchHeader patch;
    CHECK(decode_patch_group_header(in, &group) && group.patch_size == 16 && group.layer_type == type);
    CHECK(decode_patch_header(in, &patch, large) && patch.dc_offset == dc && patch.range == range);
    CHECK((large ? patch.patchids >> 16 : patch.patchids >> 5) == x);
    CHECK((large ? patch.patchids & 0xFFFF : patch.patchids & 0x1F) == y);
    CHECK(decode_patch_header(in, &patch, large) && patch.quant_wbits == END_OF_PATCHES);
}

static const U64 HANDLE = ((U64)256000 << 32) | 512000;

static U32 after(const char* message, const char* block, const char* handle, const LLSD& x, const LLSD& y)
{
    LLSD body;
    body[block][0][handle] = LLSD::handle(HANDLE);
    body[block][0]["RegionSizeX"] = x;
    body[block][0]["RegionSizeY"] = y;
    JVRegionSize::noteEvent(message, body);
    return JVRegionSize::get(HANDLE);
}

int main()
{
    for (U32 x : { 0u, 7u, 31u, 79u, 511u })
        for (U32 y : { 0u, 5u, 31u, 79u, 511u })
        {
            header(true, x, y);
            if (x < 32 && y < 32) header(false, x, y);
        }

    CHECK(JVRegionSize::get(HANDLE) == 256);
    CHECK(after("TeleportFinish", "Info", "RegionHandle", LLSD::binary(1280), LLSD::binary(1280)) == 1280);
    CHECK(after("EnableSimulator", "SimulatorInfo", "Handle", 512, 512) == 512);
    CHECK(after("CrossedRegion", "RegionData", "RegionHandle", LLSD::binary(1024), LLSD::binary(2048)) == 2048);
    CHECK(after("SomethingElse", "Info", "RegionHandle", 256, 256) == 2048);
    LLSD without; // Second Life says nothing about size
    without["Info"][0]["RegionHandle"] = LLSD::handle(HANDLE);
    JVRegionSize::noteEvent("TeleportFinish", without);
    CHECK(JVRegionSize::get(HANDLE) == 2048);
    CHECK(after("TeleportFinish", "Info", "RegionHandle", 256, 256) == 256);
    for (int bad : { 300, 100000, -5, 0 })
    {
        after("TeleportFinish", "Info", "RegionHandle", 1280, 1280);
        CHECK(after("TeleportFinish", "Info", "RegionHandle", bad, bad) == 256);
    }
    if (failures) std::printf("%d failed\n", failures);
    return failures ? 1 : 0;
}
