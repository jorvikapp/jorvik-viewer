// #703 Photo Studio in the new interface (decision 31, boards 37 to 37c): the post-processing and photography tool as a
// window of the framework (ssnewuiwindow.h), docked, floating or in its own window like every one. The window is only the
// chrome: the header with its pills, the grip, History in its ... menu, the core's lifetime. What is inside (the look row,
// the tabs, the groups, the footer) is SSPhotoStudioPanel's (ssnewuiphotostudiopanel.h), which camera mode's band is to
// host too (decision 9.3). The classic interface keeps the classic floater; without the maintainer's flag the new
// interface keeps the native one (llviewerfloaterreg.cpp).
#include "llviewerprecompiledheaders.h"

#include "ssnewuiwindow.h"
#include "ssnewuiwindowkinds.h"
#include "ssnewuiwindowroute.h"
#include "ssnewuiphotostudiodocs.h"
#include "sscameramode.h"
#include "ssnewuiphotostudiopanel.h"

#include "slphotostudio.h"

#include "llapp.h"
#include "llcallbacklist.h"
#include "llfloaterreg.h"

#include <memory>

namespace
{
constexpr char kKind[] = "photo_studio";

bool gPending = false; // an open is queued for the idle loop

class PhotoStudioWindow;
PhotoStudioWindow* findStudio();

class PhotoStudioWindow final : public SSNewUIWindow, private SSPhotoStudioPanel::Host
{
public:
    PhotoStudioWindow()
    {
        SLPhotoStudio::get(); // (the core: undo, the looks, the day cycle hold; dropped when the window closes)
        mPanel = SSPhotoStudioPanel::make(*this);
    }

    const char* rml() const override { return SSNewUIPhotoStudioDocs::photoStudioWindowRml().c_str(); }
    const char* model() const override { return "photostudio"; }
    bool        bind(Rml::DataModelConstructor& m) override { return mPanel->bind(m); }

    bool sync(F64 now) override
    {
        setTitle("Photo Studio");
        if (!mReveal.empty() && doc)
        {
            const std::string what = mReveal;
            mReveal.clear();
            if (what == "history")
                mPanel->showHistory();
            else if (what == "scopes")
                ssNewUIPhotoScopes(true);
        }
        return mPanel->sync(now);
    }

    void reveal(const std::string& arg) override { mReveal = arg; }
    bool onKey(KEY key, MASK mask) override { return mPanel->onKey(key, mask); }

    void onClosed() override
    {
        mPanel->closed();
        if (!LLApp::isExiting())
            SLPhotoStudio::close(); // (the core goes with its window, as the classic one did: its undo, the held sky)
    }

    // History, in the window's ... menu (board 37: the footer has Undo and Redo, the steps are here).
    std::vector<WhereRow> whereRows() override
    {
        std::vector<WhereRow> rows;
        WhereRow r;
        r.label = "History";
        r.run   = []()
        {
            if (PhotoStudioWindow* w = findStudio())
                w->mPanel->showHistory();
        };
        rows.push_back(std::move(r));
        return rows;
    }

private:
    // ---- what the contents ask of their host ----
    Rml::ElementDocument* panelDocument() const override { return doc; }
    void        panelDirty(const char* variable) override { dirty(variable); }
    void        panelMenu(std::vector<ssparts::MenuRow> rows, float xDp, float yDp, float widthDp) override
    {
        showMenu(std::move(rows), xDp, yDp, {}, widthDp);
    }
    bool        panelMenuOpen() const override { return menuOpen(); }
    void        panelCloseMenu() override { closeMenu(); }
    // camera mode's own tab (decision 31: in the rail's place, with the rail's Camera presets)
    std::vector<SSPhotoStudioPanel::HostTab> panelTabs() const override
    {
        if (SSCameraMode::active())
            return { SSPhotoStudioPanel::HostTab{ "camera_presets", "Camera presets" } };
        return {};
    }
    std::string panelOwner() const override { return key; }
    void        panelClassic() override
    {
        doOnIdleOneTime([]() { ssNewUIOpenClassicPhotoStudio(findStudio()); });
    }

    std::unique_ptr<SSPhotoStudioPanel> mPanel;
    std::string                         mReveal;
};

PhotoStudioWindow* findStudio()
{
    for (SSNewUIWindow* w : SSNewUIWindows::instance().windows())
        if (w && w->kind == kKind)
            if (PhotoStudioWindow* p = dynamic_cast<PhotoStudioWindow*>(w))
                return p;
    return nullptr;
}

// Opens (or toggles) the window from the idle loop: never inside a click (the World menu and camera mode's rail run in
// RmlUi).
void showNow(const std::string& what, bool toggle)
{
    gPending = false;
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (!ssNewUIPhotoStudioRoutes())
        return;
    if (toggle && what.empty())
    {
        windows.toggle(kKind);
        return;
    }
    if (SSNewUIWindow* w = windows.open(kKind))
        if (!what.empty())
            w->reveal(what);
}
} // namespace

bool ssNewUIPhotoStudioRoutes()
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    return windows.active() && ssroute::opensNative(kKind, windows.routeState());
}

void ssNewUIShowPhotoStudio(const std::string& what, bool toggle)
{
    gPending = !toggle || !findStudio();
    doOnIdleOneTime([what, toggle]() { showNow(what, toggle); });
}

bool ssNewUIPhotoStudioShown() { return gPending || findStudio() != nullptr; }

void ssNewUIClosePhotoStudio()
{
    gPending = false;
    if (PhotoStudioWindow* w = findStudio())
        SSNewUIWindows::instance().close(w);
}

void ssNewUIOpenClassicPhotoStudio(SSNewUIWindow* w)
{
    if (w)
        SSNewUIWindows::instance().close(w);
    SSNewUIClassicWindow classic; // (the routing table's bypass: the classic floater opens, once)
    LLFloaterReg::showInstance("photo_studio");
}

void ssNewUIRegisterPhotoStudio(SSNewUIWindows& windows)
{
    SSNewUIWindows::Kind k;
    k.kind    = kKind;
    k.title   = "Photo Studio";
    k.place   = { -12.f, 40.f, 384.f, 760.f }; // docked at the right on board 37
    k.minW    = 340.f;
    k.minH    = 360.f;
    k.multi   = false;
    k.restore = false; // (the core's held sky and undo start with the window: not reopened at login)
    k.make    = [](const std::string&) -> std::unique_ptr<SSNewUIWindow> { return std::make_unique<PhotoStudioWindow>(); };
    windows.registerKind(k);
}
