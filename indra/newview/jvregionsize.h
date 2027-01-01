/**
 * @file jvregionsize.h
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

#ifndef JV_REGIONSIZE_H
#define JV_REGIONSIZE_H

#include "stdtypes.h"
#include <string>

class LLSD;

// OpenSim regions can be larger than 256 m (up to 8192 m, in steps of 256). The grid says so at
// login and in the event queue's EnableSimulator, CrossedRegion and TeleportFinish, always before
// the region is created here. Main thread only.
namespace JVRegionSize
{
    // One event queue message; anything but the three above is ignored.
    void noteEvent(const std::string& message, const LLSD& body);
    void note(U64 region_handle, U32 size_x, U32 size_y);
    // Metres per side; 256 where nothing else is known.
    U32 get(U64 region_handle);
}

#endif // JV_REGIONSIZE_H
