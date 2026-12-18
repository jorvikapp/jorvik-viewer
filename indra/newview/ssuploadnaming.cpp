/**
 * @file ssuploadnaming.cpp
 * @brief Level-of-detail naming for model uploads, from the settings and the files (#703, decision 27).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Second Life Viewer Source Code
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
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"

#include "ssuploadnaming.h"

#include "lldir.h"
#include "llmeshbulkupload.h"
#include "llmodelloader.h"
#include "lltrans.h"
#include "llviewercontrol.h"

#include <type_traits>

static_assert(std::is_same<ssuploadnames::Suffixes, LLModelLoader::LODSuffixArray>::value,
              "ssuploadnames::Suffixes must be LLModelLoader::LODSuffixArray");

namespace
{
const char* const SUFFIX_SETTINGS[] =
{
    "MeshLowestLodSuffix", "MeshLowLodSuffix", "MeshMediumLodSuffix", "MeshHighLodSuffix", "MeshPhysicsSuffix"
};

ssuploadnames::Naming naming()
{
    return ssuploadnames::namingOf(gSavedSettings.getString("MeshLodNaming"));
}

ssuploadnames::Order whenUnsure()
{
    return ssuploadnames::unsureOf(gSavedSettings.getString("MeshLodNamingUnsure"));
}
}

void ssUploadNamingMigrate()
{
    if (!gSavedSettings.getBOOL("MeshLodNamingConverted"))
    {
        const ssuploadnames::Naming converted = ssuploadnames::migrate(ssUploadCustomSuffixes());
        gSavedSettings.setString("MeshLodNaming", ssuploadnames::settingOf(converted));
        gSavedSettings.setBOOL("MeshLodNamingConverted", true);
        LL_INFOS("MeshUpload") << "Level-of-detail naming set from the saved suffixes: "
                               << ssuploadnames::settingOf(converted) << LL_ENDL;
    }
}

ssuploadnames::Suffixes ssUploadCustomSuffixes()
{
    ssuploadnames::Suffixes custom;
    for (size_t i = 0; i < custom.size(); ++i)
    {
        custom[i] = gSavedSettings.getString(SUFFIX_SETTINGS[i]);
    }
    return custom;
}

ssuploadnames::Suffixes ssUploadSuffixes(const std::string& picked_path, const std::vector<std::string>& object_names,
                                         bool* sure)
{
    const ssuploadnames::Naming current = naming();
    const std::string picked = gDirUtilp->getBaseFileName(picked_path, true);
    std::vector<std::string> others;
    if (current == ssuploadnames::Naming::Automatic)
    {
        std::vector<std::string> stems;
        const std::string dir = gDirUtilp->getDirName(picked_path);
        if (!dir.empty())
        {
            for (const std::string& name : gDirUtilp->getFilesInDir(dir))
            {
                if (LLMeshBulk::isModelFile(name))
                {
                    stems.push_back(gDirUtilp->getBaseFileName(name, true));
                }
            }
        }
        others = ssuploadnames::beside(picked, stems);
        others.insert(others.end(), object_names.begin(), object_names.end());
    }
    ssuploadnames::Detected found;
    const ssuploadnames::Suffixes out =
        ssuploadnames::resolve(current, whenUnsure(), ssUploadCustomSuffixes(), picked, others, &found);
    if (sure)
    {
        *sure = found.found && found.sure;
    }
    return out;
}

ssuploadnames::Suffixes ssUploadResolveAfterLoad(const std::string& picked_path, LLModelLoader::model_list& models,
                                                 LLModelLoader::scene& scene, bool* sure)
{
    std::vector<std::string> names;
    for (const LLPointer<LLModel>& model : models)
    {
        if (const LLModel* m = model.get())
        {
            names.push_back(m->mSubmodelID > 0 && m->mLabel.size() > 1 ? m->mLabel.substr(0, m->mLabel.size() - 1)
                                                                      : m->mLabel);
        }
    }
    const ssuploadnames::Suffixes sfx = ssUploadSuffixes(picked_path, names, sure);

    std::map<const LLModel*, std::string> bases;
    for (const LLPointer<LLModel>& model : models)
    {
        if (LLModel* m = model.get())
        {
            bases[m] = ssuploadnames::labelBase(m->mLabel, m->mSubmodelID, sfx);
            m->mLabel = bases[m] + sfx[LLModel::LOD_HIGH];
        }
    }
    for (auto& entry : scene)
    {
        for (LLModelInstance& instance : entry.second)
        {
            const auto found = bases.find(instance.mModel.get());
            instance.mLabel = found != bases.end()
                                  ? found->second
                                  : ssuploadnames::labelBase(instance.mLabel,
                                                             instance.mModel ? instance.mModel->mSubmodelID : 0, sfx);
        }
    }
    return sfx;
}

std::map<std::string, ssuploadnames::Suffixes> ssUploadSuffixesByModel(const std::vector<std::string>& files)
{
    std::vector<std::string> stems;
    for (const std::string& file : files)
    {
        stems.push_back(gDirUtilp->getBaseFileName(file, true));
    }
    return ssuploadnames::ordersByModel(naming(), whenUnsure(), ssUploadCustomSuffixes(), stems);
}

std::string ssUploadTryCaption(const std::string& name)
{
    if (name.empty())
    {
        return std::string();
    }
    const ssuploadnames::TryKeys keys =
        ssuploadnames::tryKeys(ssuploadnames::tryName(name, naming(), whenUnsure(), ssUploadCustomSuffixes()));
    if (keys.level == "UploadLodNone")
    {
        return LLTrans::getString(keys.level);
    }
    LLStringUtil::format_map_t args;
    args["[LEVEL]"] = LLTrans::getString(keys.level);
    args["[ORDER]"] = LLTrans::getString(keys.order);
    return LLTrans::getString(keys.format, args);
}
