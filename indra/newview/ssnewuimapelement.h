// #703 <ssmap>: a map (the mini map, the world map) drawn as one piece of geometry per picture, as <slgraph> draws a
// graph (ssnewuigraphelement.h). The controller hands it a scene in dp (ssnewuimapscene.h); the meshes are rebuilt only
// when the scene or the element's size changed, so an unchanged map costs its draws and nothing else. Its own drawing is
// not clipped by its border: put it in a box with overflow: hidden and the radius (the kit's clip mask rounds it).
#pragma once

#include "ssnewuimapscene.h"
#include "ssrmluisession.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/Geometry.h>
#include <RmlUi/Core/Mesh.h>
#include <RmlUi/Core/RenderManager.h>

#include <map>
#include <utility>
#include <vector>

namespace ssmap
{
class MapElement final : public Rml::Element
{
public:
    explicit MapElement(const Rml::String& tag) : Rml::Element(tag) {}
    // True when the scene differed (the meshes are rebuilt at the next render).
    bool setScene(Scene scene)
    {
        if (scene == mScene)
            return false;
        mScene = std::move(scene);
        mDirty = true;
        return true;
    }
    const Scene& scene() const { return mScene; }
    size_t       meshBuilds() const { return mBuilds; }

protected:
    void OnResize() override { mDirty = true; }
    void OnRender() override
    {
        if (mDirty)
            rebuild();
        const Rml::Vector2f offset = GetAbsoluteOffset(Rml::BoxArea::Content);
        for (const auto& [geometry, texture] : mMeshes)
            geometry.Render(offset, texture);
    }

private:
    void rebuild()
    {
        mDirty = false;
        ++mBuilds;
        mMeshes.clear();
        Rml::RenderManager* rm = GetRenderManager();
        if (!rm)
            return;
        const float dp = GetContext() ? GetContext()->GetDensityIndependentPixelRatio() : 1.f;
        std::map<std::string, Rml::Texture> used;
        for (Batch& b : build(mScene, dp))
        {
            Rml::Mesh mesh;
            mesh.vertices.reserve(b.vertices.size());
            for (const Vertex& v : b.vertices)
                mesh.vertices.push_back({ { v.p.x, v.p.y }, Rml::Colourb(v.c.r, v.c.g, v.c.b, v.c.a).ToPremultiplied(), { v.uv.x, v.uv.y } });
            mesh.indices = std::move(b.indices);
            Rml::Texture texture;
            if (!b.source.empty())
            {
                auto have = mTextures.find(b.source);
                texture   = have != mTextures.end() ? have->second : rm->LoadTexture(b.source);
                used[b.source] = texture;
            }
            mMeshes.emplace_back(rm->MakeGeometry(std::move(mesh)), texture);
        }
        mTextures = std::move(used); // (pictures the map no longer shows are let go)
    }

    Scene                                              mScene;
    std::vector<std::pair<Rml::Geometry, Rml::Texture>> mMeshes;
    std::map<std::string, Rml::Texture>                mTextures;
    bool                                               mDirty  = true;
    size_t                                             mBuilds = 0;
};

// Call after every Rml::Initialise (as registerGraphElement): the instancer lives for that RmlUi session.
inline void registerMapElement() { ssrmlui::registerSessionElement<Rml::ElementInstancerGeneric<MapElement>>("ssmap"); }
} // namespace ssmap
