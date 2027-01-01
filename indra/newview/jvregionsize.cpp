/**
 * @file jvregionsize.cpp
 * @brief The size of OpenSim regions larger than 256 m
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Jorvik Viewer Source Code
 * Copyright (C) 2026, Xuruh
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"

#include "jvregionsize.h"

#include "indra_constants.h"
#include "llsd.h"
#include "llsdutil.h"

#include <map>

namespace
{
    constexpr U32 MAX_REGION_SIZE = 8192;
    std::map<U64, U32> sSizes; // only the larger ones

    U32 toU32(const LLSD& sd)
    {
        return sd.isBinary() ? ll_U32_from_sd(sd) : (U32)llmax(sd.asInteger(), 0);
    }
}

void JVRegionSize::noteEvent(const std::string& message, const LLSD& body)
{
    const char* block = message == "EnableSimulator" ? "SimulatorInfo"
                      : message == "CrossedRegion"   ? "RegionData"
                      : message == "TeleportFinish"  ? "Info" : nullptr;
    if (!block)
    {
        return;
    }
    const LLSD& info = body[block][0];
    if (info.has("RegionSizeX"))
    {
        note(ll_U64_from_sd(info[message == "EnableSimulator" ? "Handle" : "RegionHandle"]),
             toU32(info["RegionSizeX"]), toU32(info["RegionSizeY"]));
    }
}

void JVRegionSize::note(U64 region_handle, U32 size_x, U32 size_y)
{
    // The viewer's regions are square: cover the longer side.
    const U32 size = llmax(size_x, size_y);
    if (size > REGION_WIDTH_U32 && size <= MAX_REGION_SIZE && size % REGION_WIDTH_U32 == 0)
    {
        sSizes[region_handle] = size;
    }
    else
    {
        sSizes.erase(region_handle);
        if (size > REGION_WIDTH_U32)
        {
            LL_WARNS("RegionSize") << "Region size " << size_x << " x " << size_y << " is not supported" << LL_ENDL;
        }
    }
}

U32 JVRegionSize::get(U64 region_handle)
{
    const auto it = sSizes.find(region_handle);
    return it == sSizes.end() ? REGION_WIDTH_U32 : it->second;
}
