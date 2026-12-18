/**
 * @file ssuploadmaterialstore.h
 * @brief The account's uploaded-materials records on disk (upload_materials.llsd in the account's folder), so Apply
 *        materials works on a model's copies after a relog too (owner, 2026-12-08). Small: the faces' material
 *        indices, the materials' asset ids, each link's name and mesh; every record is kept
 *        (owner, 2026-12-08). Binary LLSD: read once a session, fast and small even after thousands of uploads.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 * $/LicenseInfo$
 */

#ifndef SS_UPLOADMATERIALSTORE_H
#define SS_UPLOADMATERIALSTORE_H

#include "ssuploadmaterialrules.h"

namespace ssmatstore
{
bool ready();                       // the account's folder is known (logged in)
void load(ssmat::Records& into);    // the account's records, before any of this session's
void save(const ssmat::Records& records);
}

#endif // SS_UPLOADMATERIALSTORE_H
