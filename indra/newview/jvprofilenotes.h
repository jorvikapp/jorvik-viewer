/**
 * @file jvprofilenotes.h
 * @brief Private notes about residents on grids without the AgentProfile capability (OpenSim).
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

#ifndef JV_JVPROFILENOTES_H
#define JV_JVPROFILENOTES_H

#include "lluuid.h"

#include <string>

// Whether the notes shown for this resident are the stored ones. Always true with the capability;
// over UDP they are a reply of their own, which can be late or never come.
bool jv_notes_loaded(const LLUUID& avatar_id);

// Saves the notes over UDP. False, with nothing sent, until the stored ones have loaded: they
// would be overwritten unseen.
bool jv_save_notes(const LLUUID& avatar_id, const std::string& notes);

#endif
