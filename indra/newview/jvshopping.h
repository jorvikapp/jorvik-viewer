/**
 * @file jvshopping.h
 * @brief Tells a hypergrid visitor where new things go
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

#ifndef JV_SHOPPING_H
#define JV_SHOPPING_H

namespace JVShopping
{
    // Call when something is bought, or taken from an object. Away from the home grid it
    // says once a session that new things go into My Suitcase; the user can turn it off.
    void noteNewThings();
}

#endif // JV_SHOPPING_H
