// #703 The mini map (decision 38, boards 46 and 46b): a corner map over the world in the new interface, in place of
// the classic mini map floater while the new interface runs. One document (ssnewuiminimapdocs.h, model "minimap")
// with an <ssmap> (ssnewuimapelement.h) the controller fills each frame from ssmm::compose (ssminimapmodel.h): the
// regions' ground, the people around you and you. Its key and every classic way of opening the mini map show and hide
// it (NewUIMiniMapShown); its menu holds the spot's actions and every classic mini map setting.
#pragma once

#include <functional>

namespace Rml
{
class Context;
class Element;
class ElementDocument;
}

class LLVector3d;

class SSNewUIMiniMap
{
public:
    using DocumentLoader = std::function<Rml::ElementDocument*(const char* rml, const char* name)>;

    static SSNewUIMiniMap& instance();
    bool start(Rml::Context* context, const DocumentLoader& load);
    void stop();
    bool reload(const DocumentLoader& load);
    bool active() const;
    bool ownsDocument(const Rml::ElementDocument* doc) const;
    // Per frame: `world` in world (logged in, not camera mode), `topDp` the bottom of the top strip (the bar and the
    // status area), `leftDp` a panel docked on the left. True when the document changed.
    bool sync(bool world, float topDp, float leftDp);
    // A right press on it (`xDp`, `yDp` from the window's top left): a person's menu on a dot, else the map's menu.
    bool rightPress(Rml::Element* hover, float xDp, float yDp);

    // Shown or hidden (the classic mini map's key and toggles come here while the new interface runs).
    void toggle();
    void show(bool on);
    bool shown() const;
};

// #703 A map spot's actions, shared by the mini map and the world map (ssnewuiminimap.cpp): About Land for the parcel
// there, its link copied, a mark named and added there.
void ssNewUIMapAboutLand(const LLVector3d& pos);
void ssNewUIMapCopyLink(const LLVector3d& pos);
void ssNewUIMapAddMark(const LLVector3d& pos);
