// #703 The land model (sllandedit.h).
#include "llviewerprecompiledheaders.h"

#include "sllandedit.h"

#include "llagent.h"
#include "llavataractions.h"
#include "llfloaterreg.h"
#include "llgroupactions.h"
#include "llparcelselection.h"
#include "lltoolbrush.h"
#include "lltoolmgr.h"
#include "lltoolselectland.h"
#include "llviewercontrol.h"
#include "llviewerparcelmgr.h"
#include "llviewerregion.h"
#include "llviewerwindow.h"
#include "llworld.h"
#include "roles_constants.h"

#include <cmath>

namespace
{
// The inputs classic's checks read, for a parcel in a region (LLToolBrushLand::canTerraformParcel / canTerraformRegion,
// LLPanelLandInfo::refresh).
slbuild::ParcelInput inputFor(const LLParcel* parcel, LLViewerRegion* region)
{
    slbuild::ParcelInput in;
    in.godMode       = gAgent.isGodlike();
    in.estateManager = gAgent.canManageEstate();
    if (region)
    {
        in.regionBlocksTerraform = region->getRegionFlag(REGION_FLAGS_BLOCK_TERRAFORM);
        in.regionName            = region->getName();
    }
    in.parcelKnown = parcel != nullptr;
    if (parcel)
    {
        in.parcelName           = parcel->getName();
        in.isOwner              = parcel->getOwnerID() == gAgent.getID() || (region && parcel->getOwnerID() == region->getOwner());
        in.groupMayTerraform    = parcel->getIsGroupOwned();
        in.inGroup              = parcel->getIsGroupOwned() && gAgent.hasPowerInGroup(parcel->getOwnerID(), GP_LAND_ALLOW_EDIT_LAND);
        in.everyoneMayTerraform = parcel->getAllowTerraform();
    }
    return in;
}
} // namespace

slbuild::Terraform SLLandEdit::terraformAt(LLViewerRegion* region, const LLVector3d& spot)
{
    // classic's check, on the parcel under the pointer (LLViewerParcelMgr's hover parcel). That parcel is the last
    // reply, which lags the pointer: it counts only when it is known to cover the spot. Its box is in global meters,
    // from the region that sent it, so that must be the spot's region; and the box is the parcel's real cells only when
    // the parcel fills it (a rectangle): any other shape's box also holds its neighbours' cells. Otherwise it is
    // "not known" and the server decides, as classic's stroke did.
    LLViewerParcelMgr* mgr = LLViewerParcelMgr::getInstance();
    const LLParcel* parcel = mgr->getHoverParcel();
    if (parcel)
    {
        const LLVector3d& ws = mgr->getHoverParcelWestSouth();
        const LLVector3d& en = mgr->getHoverParcelEastNorth();
        const bool inBox = spot.mdV[VX] >= ws.mdV[VX] && spot.mdV[VX] < en.mdV[VX]
                        && spot.mdV[VY] >= ws.mdV[VY] && spot.mdV[VY] < en.mdV[VY];
        const double boxArea = (en.mdV[VX] - ws.mdV[VX]) * (en.mdV[VY] - ws.mdV[VY]);
        const bool filled = parcel->getArea() > 0 && std::fabs(boxArea - (double)parcel->getArea()) < 1.0;
        const bool sameRegion = region && LLWorld::getInstance()->getRegionFromPosGlobal((ws + en) * 0.5) == region;
        if (!inBox || !filled || !sameRegion)
            parcel = nullptr;
    }
    return slbuild::terraformAllowed(inputFor(parcel, region));
}

bool SLLandEdit::landToolCurrent()
{
    LLTool* t = LLToolMgr::getInstance()->getCurrentTool();
    return t == LLToolBrushLand::getInstance() || t == LLToolSelectLand::getInstance();
}

SLLandEdit::State SLLandEdit::read()
{
    State s;
    LLTool* tool = LLToolMgr::getInstance()->getCurrentTool();
    s.terraform  = tool == LLToolBrushLand::getInstance();
    s.landTool   = s.terraform || tool == LLToolSelectLand::getInstance();
    s.brush      = slbuild::brushOf(gSavedSettings.getS32("RadioLandBrushAction"));
    s.size       = int(std::lround(slbuild::clampBrushSize(gSavedSettings.getF32("LandBrushSize"))));
    s.strength   = float(slbuild::clampBrushForce(gSavedSettings.getF32("LandBrushForce")));
    s.height     = gSavedSettings.getF32("LandBrushSetHeight");
    s.showOwners = gSavedSettings.getBOOL("ShowParcelOwners");

    LLViewerParcelMgr* mgr = LLViewerParcelMgr::getInstance();

    // Terraform: classic checks the parcel under the pointer when the stroke starts
    LLParcel* under = mgr->getHoverParcel();
    if (!under)
        under = mgr->getAgentParcel();
    s.terra = slbuild::terraformAllowed(inputFor(under, gAgent.getRegion()));
    if (under)
        s.brushParcel = under->getName();

    // Select land: classic's panel refresh
    LLParcelSelectionHandle sel    = mgr->getParcelSelection();
    LLParcel*               parcel = sel ? sel->getParcel() : nullptr;
    LLViewerRegion*         region = mgr->getSelectionRegion();
    if (!parcel || !region)
        return s;
    s.selected   = true;
    s.parcel     = parcel->getName();
    s.ownerId    = parcel->getOwnerID();
    s.groupOwned = parcel->getIsGroupOwned();
    s.area       = mgr->getSelectedArea();
    s.total      = parcel->getArea();
    s.width      = mgr->getSelectionWidth();
    s.depth      = mgr->getSelectionHeight();
    s.objects    = parcel->getPrimCount();
    s.maxObjects = ll_round(parcel->getMaxPrimCapacity() * parcel->getParcelPrimBonus());

    slbuild::ParcelInput in = inputFor(parcel, region);
    const LLUUID& buyer     = parcel->getAuthorizedBuyerID();
    const bool forSale = parcel->getForSale() && (parcel->getSalePrice() > 0 || buyer.notNull());
    const bool canBuy  = forSale && parcel->getOwnerID() != gAgent.getID() && (buyer == gAgent.getID() || buyer.isNull());
    in.forSaleToYou    = (parcel->isPublic() && !sel->getMultipleOwners()) || canBuy;

    const bool ownerRelease = LLViewerParcelMgr::isParcelOwnedByAgent(parcel, GP_LAND_RELEASE);
    const bool ownerDivide  = LLViewerParcelMgr::isParcelOwnedByAgent(parcel, GP_LAND_DIVIDE_JOIN);
    const bool regionOwned  = parcel->getOwnerID() == region->getOwner();
    const bool managerRelease = gAgent.canManageEstate() && regionOwned;
    const bool managerDivide  = gAgent.canManageEstate() && (regionOwned || ownerDivide);
    in.canRelease = ownerRelease || managerRelease || gAgent.isGodlike();
    // (only mainland regions are subdivided by their owners)
    in.canDivide = region->getRegionFlag(REGION_FLAGS_ALLOW_PARCEL_CHANGES) ? (ownerDivide || managerDivide || gAgent.isGodlike())
                                                                             : (managerDivide || gAgent.isGodlike());
    in.ownsSome           = sel->getSelfCount() > 0 || parcel->getOwnerID() == gAgent.getID();
    in.ownsAll            = sel->getSelfCount() > 0 && !sel->hasOthersSelected();
    in.wholeParcel        = sel->getWholeParcelSelected();
    in.parcelsInSelection = sel->getMultipleOwners() ? 2 : 1;
    s.actions             = slbuild::landActions(in);
    return s;
}

void SLLandEdit::selectTool(bool terraform)
{
    LLToolset* set = LLToolMgr::getInstance()->getCurrentToolset();
    if (!set)
        return;
    if (terraform)
        set->selectTool(LLToolBrushLand::getInstance());
    else
        set->selectTool(LLToolSelectLand::getInstance());
}

void SLLandEdit::setBrush(slbuild::Brush brush)
{
    // (classic's radio: the brush tool, then the action)
    selectTool(true);
    gSavedSettings.setS32("RadioLandBrushAction", slbuild::brushIndex(brush));
}

void SLLandEdit::setSize(int meters) { gSavedSettings.setF32("LandBrushSize", F32(slbuild::clampBrushSize(meters))); }

void SLLandEdit::setStrength(float force) { gSavedSettings.setF32("LandBrushForce", F32(slbuild::clampBrushForce(force))); }

void SLLandEdit::setHeight(float meters) { gSavedSettings.setF32("LandBrushSetHeight", llclamp(meters, -100.f, 4096.f)); }

void SLLandEdit::setShowOwners(bool on) { gSavedSettings.setBOOL("ShowParcelOwners", on); }

void SLLandEdit::subdivide() { LLViewerParcelMgr::getInstance()->startDivideLand(); }

void SLLandEdit::join() { LLViewerParcelMgr::getInstance()->startJoinLand(); }

void SLLandEdit::buy() { LLViewerParcelMgr::getInstance()->startBuyLand(); }

// (the classic warning, ReleaseLandWarning, asks first; its answer sends)
void SLLandEdit::abandon() { LLViewerParcelMgr::getInstance()->startReleaseLand(); }

void SLLandEdit::aboutLand()
{
    // classic's About button: promote a rectangle to the parcel it covers, then About Land
    LLViewerParcelMgr* mgr = LLViewerParcelMgr::getInstance();
    LLParcelSelectionHandle sel = mgr->getParcelSelection();
    if (sel && !sel->getWholeParcelSelected())
        mgr->selectParcelInRectangle();
    LLFloaterReg::showInstance("about_land");
}

bool SLLandEdit::pointerOnLand(int x, int y)
{
    LLVector3d spot;
    return gViewerWindow && gViewerWindow->mousePointOnLandGlobal(x, y, &spot);
}

void SLLandEdit::showOwner(const LLUUID& id, bool group)
{
    if (id.isNull())
        return;
    if (group)
        LLGroupActions::show(id);
    else
        LLAvatarActions::showProfile(id);
}
