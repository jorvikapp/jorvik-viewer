/**
 * @file ssuploadmaterialstore.cpp
 * @brief The account's uploaded-materials records on disk (see ssuploadmaterialstore.h).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"

#include "ssuploadmaterialstore.h"

#include "lldir.h"
#include "llfile.h"
#include "llsdserialize.h"

namespace
{
std::string storePath()
{
    return gDirUtilp->getLindenUserDir().empty() ? std::string()
                                                 : gDirUtilp->getExpandedFilename(LL_PATH_PER_SL_ACCOUNT, "upload_materials.llsd");
}
LLSD strings(const std::vector<std::string>& v)
{
    LLSD out = LLSD::emptyArray();
    for (const std::string& s : v)
        out.append(s);
    return out;
}
std::vector<std::string> strings(const LLSD& v)
{
    std::vector<std::string> out;
    for (LLSD::array_const_iterator it = v.beginArray(); it != v.endArray(); ++it)
        out.push_back(it->asString());
    return out;
}
} // namespace

bool ssmatstore::ready()
{
    return !storePath().empty();
}

void ssmatstore::load(ssmat::Records& into)
{
    const std::string path = storePath();
    llifstream        file(path.c_str(), std::ios::binary);
    if (path.empty() || !file.is_open())
        return;
    LLSD all;
    if (LLSDSerialize::fromBinary(all, file, LLSDSerialize::SIZE_UNLIMITED) <= 0 || !all.isArray())
    {
        LL_WARNS("UploadMaterials") << "Could not read " << path << LL_ENDL;
        return;
    }
    for (LLSD::array_const_iterator it = all.beginArray(); it != all.endArray(); ++it)
    {
        const LLSD&   in = *it;
        ssmat::Record r;
        r.item           = in["item"].asString();
        r.asset          = in["asset"].asString();
        r.model          = in["model"].asString();
        r.asked          = in["asked"].asBoolean();
        r.materialNames  = strings(in["names"]);
        r.materialAssets = strings(in["assets"]);
        r.materialAssets.resize(r.materialNames.size());
        for (LLSD::array_const_iterator l = in["links"].beginArray(); l != in["links"].endArray(); ++l)
        {
            ssmat::RecordLink link;
            link.name = (*l)["name"].asString();
            link.mesh = (*l)["mesh"].asString();
            for (LLSD::array_const_iterator f = (*l)["faces"].beginArray(); f != (*l)["faces"].endArray(); ++f)
            {
                const int m = f->asInteger();
                link.faceMaterial.push_back(m >= 0 && size_t(m) < r.materialNames.size() ? m : -1);
            }
            r.links.push_back(std::move(link));
        }
        if (!r.item.empty() && !r.links.empty())
            into.add(std::move(r));
    }
    LL_INFOS("UploadMaterials") << into.size() << " uploaded models' materials read from " << path << LL_ENDL;
}

void ssmatstore::save(const ssmat::Records& records)
{
    const std::string path = storePath();
    if (path.empty())
        return;
    LLSD all = LLSD::emptyArray();
    for (const ssmat::Record& r : records.all())
    {
        LLSD out;
        out["item"]   = r.item;
        out["asset"]  = r.asset;
        out["model"]  = r.model;
        out["asked"]  = r.asked;
        out["names"]  = strings(r.materialNames);
        out["assets"] = strings(r.materialAssets);
        LLSD links    = LLSD::emptyArray();
        for (const ssmat::RecordLink& l : r.links)
        {
            LLSD link;
            link["name"] = l.name;
            link["mesh"] = l.mesh;
            LLSD faces   = LLSD::emptyArray();
            for (int m : l.faceMaterial)
                faces.append(m);
            link["faces"] = faces;
            links.append(link);
        }
        out["links"] = links;
        all.append(out);
    }
    llofstream file(path.c_str(), std::ios::binary);
    if (!file.is_open() || !LLSDSerialize::toBinary(all, file))
        LL_WARNS("UploadMaterials") << "Could not write " << path << LL_ENDL;
}
