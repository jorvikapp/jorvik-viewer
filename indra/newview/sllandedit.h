// #703 The land model (decision 30, one model for classic Edit's land tools and the new interface's Land window):
// reading the parcel under the brush and the selected land the way classic's land panel and brush tool do, and sending
// the classic calls (the brush settings, LLViewerParcelMgr's subdivide, join, buy and abandon, which ask first). The
// rules (what is allowed, which actions apply, the words) are slbuildrules.h's.
#pragma once

#include "llparcel.h"
#include "lluuid.h"
#include "slbuildrules.h"

#include <string>

class LLViewerRegion;

class SLLandEdit
{
public:
    struct State
    {
        bool                landTool  = false; // a land tool is the current one
        bool                terraform = false; // the brush (else Select land)
        // Terraform: the parcel under the brush (else the one you stand on)
        slbuild::Terraform  terra;
        std::string         brushParcel;
        slbuild::Brush      brush = slbuild::Brush::Flatten;
        int                 size = 2;
        float               strength = 1.f, height = 0.f;
        // Select land: the selected parcel or area
        bool                selected = false;
        slbuild::LandActions actions;
        int                 area = 0, total = 0, objects = 0, maxObjects = 0;
        float               width = 0.f, depth = 0.f;
        std::string         parcel;
        LLUUID              ownerId;
        bool                groupOwned = false, showOwners = false;
    };

    static State read();
    // Whether the brush may change the terrain under the pointer (the region's switch, then the parcel; classic's checks, the
    // rules in slbuildrules.h). The brush tool asks it before it sends, so a refused stroke sends nothing.
    static slbuild::Terraform terraformAt(LLViewerRegion* region, const LLVector3d& spot);
    // true: the brush; false: Select land
    static void  selectTool(bool terraform);
    static bool  landToolCurrent();
    static void  setBrush(slbuild::Brush brush);
    static void  setSize(int meters);
    static void  setStrength(float force);
    static void  setHeight(float meters);
    static void  setShowOwners(bool on);
    // classic's buttons (each asks first where classic does)
    static void  subdivide();
    static void  join();
    static void  buy();
    static void  abandon();
    static void  aboutLand();
    // Where the pointer is over the land (global), for the brush's label; false off the land.
    static bool  pointerOnLand(int x, int y);
    // The owner's card (the person's profile, or the group's).
    static void  showOwner(const LLUUID& id, bool group);
};
