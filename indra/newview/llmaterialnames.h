/**
 * @file llmaterialnames.h
 * @brief The names glTF materials and their textures upload under (#703, decision 27).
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

#ifndef LL_LLMATERIALNAMES_H
#define LL_LLMATERIALNAMES_H

// Plain strings only (host-tested by scripts/check/test_material_names.cpp). Callers still pass the results
// through LLInventoryObject::correctInventoryName.

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace LLMaterialNames
{
    // The classic words for each texture slot, in LLGLTFMaterial::TextureInfo order: base, normal, ORM, emissive.
    inline const std::string& mapWord(int slot)
    {
        static const std::string words[4] = { "Base Color", "Normal", "Metallic Roughness", "Emissive" };
        static const std::string none;
        return slot >= 0 && slot < 4 ? words[slot] : none;
    }

    // A material: its own name, else the scene's, else the file's. Classic (UploadMaterialNames = "file"):
    // "<file> (<material or scene>)", or the file's name alone.
    inline std::string material(const std::string& file_base, const std::string& material_name,
                                const std::string& scene_name, bool classic)
    {
        const std::string& own = !material_name.empty() ? material_name : scene_name;
        if (classic)
        {
            return own.empty() ? file_base : file_base + " (" + own + ")";
        }
        return own.empty() ? file_base : own;
    }

    // The image a material's texture slot shows: textures[texture_index].source; -1 when there is none.
    inline int imageOf(int texture_index, const std::vector<int>& texture_sources)
    {
        if (texture_index < 0 || texture_index >= (int)texture_sources.size())
        {
            return -1;
        }
        return texture_sources[(size_t)texture_index];
    }

    // A path's file name without its extension, '/' and '\' both separators.
    inline std::string fileStem(const std::string& path)
    {
        const size_t slash = path.find_last_of("/\\");
        std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
        const size_t dot = name.find_last_of('.');
        if (dot != std::string::npos && dot > 0)
        {
            name.erase(dot);
        }
        return name;
    }

    // What a texture is known by in the file. Own naming: the image's name, else the file name of its uri (a data
    // uri is no name), else "". Classic: the uri's file name with the slot's word appended unless it is already in
    // it, or the word alone (as LLMaterialEditor::getImageNameFromUri always did; the image's name was not used).
    inline std::string part(const std::string& image_name, const std::string& image_uri, int slot, bool classic)
    {
        const bool data_uri = image_uri.compare(0, 5, "data:") == 0;
        if (!classic)
        {
            if (!image_name.empty())
            {
                return image_name;
            }
            return image_uri.empty() || data_uri ? std::string() : fileStem(image_uri);
        }
        std::string stem = data_uri ? std::string() : fileStem(image_uri);
        if (stem.length() > 64)
        {
            stem = stem.substr(0, 63);
        }
        auto squash = [](std::string s)
        {
            std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
            s.erase(std::remove_if(s.begin(), s.end(), [](unsigned char c) { return std::isspace(c) != 0; }), s.end());
            return s;
        };
        const std::string& word = mapWord(slot);
        if (!stem.empty() && squash(stem).find(squash(word)) != std::string::npos)
        {
            return stem;
        }
        return stem.empty() ? word : stem + " (" + word + ")";
    }

    // The name a texture uploads under. Own naming: its part, else "<material> (<word>)" (the slot's word alone,
    // which the editor fills in for an unnamed image, counts as no name). Classic: "<material>: <part>".
    inline std::string texture(const std::string& material_name, int slot, const std::string& texture_part, bool classic)
    {
        if (classic)
        {
            return material_name + ": " + (texture_part.empty() ? mapWord(slot) : texture_part);
        }
        if (texture_part.empty() || texture_part == mapWord(slot))
        {
            return material_name + " (" + mapWord(slot) + ")";
        }
        return texture_part;
    }

    // #703 UploadTextureNames (board 32): what a texture is known by under own naming. "image" (the default)
    // keeps the file's image name; "material" gives none, so texture() names it "<material> (<map>)".
    inline std::string textureKnownAs(const std::string& part, const std::string& texture_names)
    {
        return texture_names == "material" ? std::string() : part;
    }
}

#endif // LL_LLMATERIALNAMES_H
