/**
 * @file jvhypergrid.h
 * @brief Names OpenSim gives inventory folders while the user visits another grid.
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

#ifndef JV_HYPERGRID_H
#define JV_HYPERGRID_H

#include <string>
#include <string_view>

// On a hypergrid teleport the home grid renames every folder directly under the
// inventory root to "<name> (Unavailable)" (in the viewer only; coming home
// restores the names), except "My Suitcase" and "Current Outfit". The visited
// grid can only read and write inside "My Suitcase".
namespace JVHypergrid
{
    inline constexpr std::string_view UNAVAILABLE_SUFFIX = " (Unavailable)";
    inline constexpr std::string_view SUITCASE_NAME = "My Suitcase";

    inline bool isUnavailable(std::string_view name)
    {
        return name.size() > UNAVAILABLE_SUFFIX.size()
            && name.substr(name.size() - UNAVAILABLE_SUFFIX.size()) == UNAVAILABLE_SUFFIX;
    }

    // True when a folder called folder_name is the one known as wanted, at home or away.
    inline bool isFolderNamed(std::string_view folder_name, std::string_view wanted)
    {
        if (folder_name == wanted)
        {
            return true;
        }
        return isUnavailable(folder_name)
            && folder_name.substr(0, folder_name.size() - UNAVAILABLE_SUFFIX.size()) == wanted;
    }
}

// The viewer's own inventory folders were called "#Slipstream..." before the
// rename to Jorvik. The old names are still found, and renamed when at home.
namespace JVLegacyNames
{
    inline constexpr std::string_view AO_FOLDER = "#Slipstream AO";
    inline constexpr std::string_view HELPER_FOLDER = "#Slipstream";
    inline constexpr std::string_view HELPER_OBJECT = "#Slipstream Helper";
}

#endif // JV_HYPERGRID_H
