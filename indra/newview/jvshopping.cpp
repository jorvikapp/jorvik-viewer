/**
 * @file jvshopping.cpp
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

#include "llviewerprecompiledheaders.h"

#include "jvshopping.h"

#include "jvhypergrid.h"
#include "llinventorymodel.h"
#include "llnotificationsutil.h"
#include "llviewerinventory.h"

void JVShopping::noteNewThings()
{
    static bool said = false;
    const LLViewerInventoryCategory* objects = gInventory.getCategory(gInventory.findCategoryUUIDForType(LLFolderType::FT_OBJECT));
    if (said || !objects || !JVHypergrid::isUnavailable(objects->getName()))
    {
        return;
    }
    said = true;
    LLNotificationsUtil::add("ShoppingAwayFromHome");
}
