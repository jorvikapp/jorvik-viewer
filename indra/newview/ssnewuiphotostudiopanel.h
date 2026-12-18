// #703 Photo Studio's contents (decision 31, boards 37 to 37c): the look row, the Find row, the tabs, the groups, the footer
// and the tip card, with their model ("photostudio", ssnewuiphotostudioview.h), their events and their reading of the shared
// core. They know no window: the new interface's window (ssnewuiphotostudio.cpp) hosts them today and camera mode's band is
// to host the same ones (decision 9.3). A host puts SSNewUIPhotoStudioDocs::kPhotoStudioPanelRml (and its style) inside its
// own element with data-model="photostudio", hands the model to bind(), calls sync() each frame and onKey() with its keys,
// closed() when it goes, and answers the Host calls below. A host may add tabs of its own after the shared ones (camera
// mode: Lighting, Camera presets); on one of them the contents show no groups and the host fills #pshost.
#pragma once

#include "ssnewuiparts.h"
#include "stdtypes.h"
#include "llkeyboard.h"

#include <RmlUi/Core/DataModelHandle.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Rml
{
class ElementDocument;
}

class SSPhotoStudioPanel
{
public:
    // A tab only one host has, after the shared ones.
    struct HostTab
    {
        std::string id;    // its own name (not a catalog page: "lighting", "camera_presets")
        std::string label; // "Lighting"
    };

    class Host
    {
    public:
        virtual ~Host() = default;
        // The document the contents are in (focus, the pointer, where menus open), or null before it loads.
        virtual Rml::ElementDocument* panelDocument() const = 0;
        // A model variable changed (the host's own dirty: it captures again).
        virtual void panelDirty(const char* variable) = 0;
        // A menu at xDp, yDp from the document's top left, widthDp wide.
        virtual void panelMenu(std::vector<ssparts::MenuRow> rows, float xDp, float yDp, float widthDp) = 0;
        // Whether a menu of the host's is open, and closing it (a menu button's second press closes its menu).
        virtual bool panelMenuOpen() const = 0;
        virtual void panelCloseMenu() = 0;
        // The host's key: what the color picker it opens closes with.
        virtual std::string panelOwner() const = 0;
        // "Open classic Photo Studio": the host closes and the classic floater opens.
        virtual void panelClassic() = 0;
        // The host's own tabs, after the shared ones; none by default.
        virtual std::vector<HostTab> panelTabs() const { return {}; }
        // One of them was chosen ("" for a shared tab): the host fills #pshost.
        virtual void panelHostTab(const std::string& id) {}
    };

    static std::unique_ptr<SSPhotoStudioPanel> make(Host& host);
    virtual ~SSPhotoStudioPanel() = default;

    virtual bool bind(Rml::DataModelConstructor& m) = 0;
    // Reads the core every quarter second (or at once after a change); true while the tip card moves (capture again).
    virtual bool sync(F64 now) = 0;
    // Photo Studio's keys (undo, redo, its toggles); true when used.
    virtual bool onKey(KEY key, MASK mask) = 0;
    // The host goes: the section page is dropped, events are ignored from now on.
    virtual void closed() = 0;
    // The History menu (the window has it in its ... menu).
    virtual void showHistory() = 0;
    // The host tab shown, or "".
    virtual std::string hostTab() const = 0;
};
