// #703 Build mode, asked of one place (slbuildmode.h).
#include "llviewerprecompiledheaders.h"

#include "slbuildmode.h"

#include "sllandedit.h"
#include "ssnewuiwindowkinds.h"

#include "llagent.h"
#include "llagentcamera.h"
#include "llfloaterreg.h"
#include "llfloatertools.h"
#include "llselectmgr.h"
#include "lltoolcomp.h"
#include "lltoolmgr.h"
#include "llviewercontrol.h"
#include "llviewerjoystick.h"
#include "llviewermenu.h"
#include "llviewerparcelmgr.h"
#include "llviewerwindow.h"

namespace
{
bool                       gNativeOpen = false; // the Edit window
bool                       gLandOpen   = false; // the Land window
SLBuildMode::NativeView    gNative;
SLBuildMode::NativeView    gLand;
LLObjectSelectionHandle    gObjectSelection;
LLSafeHandle<LLParcelSelection> gParcelSelection;
}

bool SLBuildMode::nativeOpen() { return gNativeOpen || gLandOpen; }

bool SLBuildMode::isOpen() { return gNativeOpen || gLandOpen || (gFloaterTools && gFloaterTools->getVisible()); }

bool SLBuildMode::isShown() { return gNativeOpen || gLandOpen || (gFloaterTools && gFloaterTools->isShown()); }

bool SLBuildMode::isMinimized() { return !gNativeOpen && !gLandOpen && gFloaterTools && gFloaterTools->isMinimized(); }

void SLBuildMode::setNativeView(const NativeView& view) { gNative = view; }

bool SLBuildMode::nativeRoutes() { return gNative.routes && gNative.open && gNative.routes(); }

void SLBuildMode::setNativeOpen(bool open) { gNativeOpen = open; }

void SLBuildMode::setLandOpen(bool open) { gLandOpen = open; }

bool SLBuildMode::landOpen() { return gLandOpen; }

void SLBuildMode::setLandView(const NativeView& view) { gLand = view; }

bool SLBuildMode::landRoutes() { return gLand.routes && gLand.open && gLand.routes(); }

void SLBuildMode::toggle(bool verifyCanEdit)
{
    if (!gFloaterTools)
        return;
    // the new Edit window open: Ctrl+B switches it between Create and editing, in place (the owner, 2026-12-13);
    // the Land window and classic's floater keep the toggle
    if (gNativeOpen && !gLandOpen && ssNewUIEditToggleCreate())
        return;
    if (isShown())
        leave();
    else
        enter(verifyCanEdit);
}

void SLBuildMode::enter(bool verifyCanEdit)
{
    if (!gFloaterTools)
        return;
    if (nativeRoutes())
    {
        if (!gNativeOpen)
            gNative.open("");
    }
    else
    {
        if (!gFloaterTools->isShown())
            gFloaterTools->openFloater();
        if (!gFloaterTools->isFrontmost())
            gFloaterTools->setVisibleAndFrontmost(true);
    }

    if (verifyCanEdit && !LLToolMgr::getInstance()->canEdit())
        return;

    ECameraMode camMode = gAgentCamera.getCameraMode();
    if (CAMERA_MODE_MOUSELOOK == camMode || CAMERA_MODE_CUSTOMIZE_AVATAR == camMode)
    {
        // pull the user out of mouselook or appearance mode when entering build mode
        handle_reset_view();
    }

    if (gSavedSettings.getBOOL("EditCameraMovement"))
    {
        // camera should be set
        if (LLViewerJoystick::getInstance()->getOverrideCamera())
        {
            handle_toggle_flycam();
        }

        if (gAgentCamera.getFocusOnAvatar())
        {
            // zoom in if we're looking at the avatar
            gAgentCamera.setFocusOnAvatar(false, ANIMATE);
            gAgentCamera.setFocusGlobal(gAgent.getPositionGlobal() + 2.0 * LLVector3d(gAgent.getAtAxis()));
            gAgentCamera.cameraZoomIn(0.666f);
            gAgentCamera.cameraOrbitOver(30.f * DEG_TO_RAD);
        }
    }

    LLToolMgr::getInstance()->setCurrentToolset(gBasicToolset);
    LLToolMgr::getInstance()->getCurrentToolset()->selectTool(LLToolCompCreate::getInstance());

    gAgentCamera.resetView(false);

    // avoid spurious avatar movements
    LLViewerJoystick::getInstance()->setNeedsReset();
}

void SLBuildMode::leave()
{
    if (!isOpen())
    {
        if (gNative.close) // (an open still queued for the next frame is cancelled)
            gNative.close();
        if (gLand.close)
            gLand.close();
        return;
    }

    closeView();
    if (gSavedSettings.getBOOL("EditCameraMovement"))
    {
        // just reset the view, will pull us out of edit mode
        handle_reset_view();
    }
    else
    {
        // manually disable edit mode, but do not affect the camera
        gAgentCamera.resetView(false);
        LLFloaterReg::hideInstance("build");
        gViewerWindow->showCursor();
    }
    // avoid spurious avatar movements pulling out of edit mode
    LLViewerJoystick::getInstance()->setNeedsReset();
}

bool SLBuildMode::showNative()
{
    if (SLLandEdit::landToolCurrent() && landRoutes())
    {
        if (!gLandOpen)
            gLand.open("");
        return true;
    }
    if (!nativeRoutes())
        return false;
    if (!gNativeOpen)
        gNative.open("");
    return true;
}

void SLBuildMode::closeView()
{
    bool closed = false;
    if (gNativeOpen && gNative.close)
    {
        gNative.close();
        closed = true;
    }
    if (gLandOpen && gLand.close)
    {
        gLand.close();
        closed = true;
    }
    if (!closed && gFloaterTools && gFloaterTools->getVisible())
        gFloaterTools->closeFloater();
}

void SLBuildMode::begin()
{
    gParcelSelection = LLViewerParcelMgr::getInstance()->getFloatingParcelSelection();
    gObjectSelection = LLSelectMgr::getInstance()->getEditSelection();
}

void SLBuildMode::end()
{
    LLViewerJoystick::getInstance()->moveAvatar(false);

    LLSelectMgr::getInstance()->showGLTFMaterial();

    // Different from handle_reset_view in that it doesn't actually
    //   move the camera if EditCameraMovement is not set.
    gAgentCamera.resetView(gSavedSettings.getBOOL("EditCameraMovement"));

    // exit component selection mode
    LLSelectMgr::getInstance()->promoteSelectionToRoot();
    gSavedSettings.setBOOL("EditLinkedParts", false);

    gViewerWindow->showCursor();

    LLFloaterTools::resetToolState();

    gParcelSelection = nullptr;
    gObjectSelection = nullptr;

    // Switch back to basic toolset
    LLToolMgr::getInstance()->setCurrentToolset(gBasicToolset);
    // we were already in basic toolset, using build tools
    // so manually reset tool to default (pie menu tool)
    LLToolMgr::getInstance()->getCurrentToolset()->selectFirstTool();

    LLFloaterReg::hideInstance("media_settings");

    // hide the advanced object weights floater
    LLFloaterReg::hideInstance("object_weights");

    // hide gltf material editor
    LLFloaterReg::hideInstance("live_material_editor");

    if (LLFloaterTools::sPreviousFocusOnAvatar)
    {
        LLFloaterTools::sPreviousFocusOnAvatar = false;
        gAgentCamera.setAllowChangeToFollow(true);
    }
}
