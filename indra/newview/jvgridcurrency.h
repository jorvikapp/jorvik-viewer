/**
 * @file jvgridcurrency.h
 * @brief Learns what the grid calls its money, and where it is bought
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

#ifndef JV_GRIDCURRENCY_H
#define JV_GRIDCURRENCY_H

#include <string>

namespace JVGridCurrency
{
    // The login answer may name it, before any window is made.
    void setFromLogin(const std::string& name);
    // Each region may too (SimulatorFeatures, OpenSimExtras): a visit to another grid
    // changes the money. Call when we change region and when a region's features arrive.
    // Where the region does not, its grid's info page is asked (CurrencySymbol).
    void update();
    // Where currency.php and landtool.php are: the region's own, else the login grid's.
    std::string helperURI();
}

#endif // JV_GRIDCURRENCY_H
