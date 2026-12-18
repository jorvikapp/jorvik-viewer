// #703 The links model (decision 29, board 33f): the selected linkset's links, root first, and the faces of one link, for
// the new interface's Edit window (its Links tab), read the way classic Edit's Links tab does (LLPanelObjectLinks, #252).
// A link or face is selected as stage 1's stepping selects (SLObjectEdit::selectPart); Link and Unlink are classic's
// (LLSelectMgr::linkObjects / unlinkObjects, shown by enableLinkObjects / enableUnlinkObjects), for the window's header
// and its Links tab alike.
//
// Names: LLSelectNode holds a name and description only for a selected prim (they arrive with its ObjectProperties), so
// they are kept here whenever seen and, for a link never seen selected, asked for with RequestObjectPropertiesFamily (a
// few a frame). The cache is shared with classic's Links tab, which reads and fills it the same way.
#pragma once

#include "lluuid.h"
#include "stdtypes.h"
#include "v4color.h"

#include <string>
#include <vector>

class LLViewerObject;

class SLLinkset
{
public:
    struct Link
    {
        int         number = 0; // the link number: the root 1, its children 2.. in order (the selection line's)
        LLUUID      id;
        std::string name, desc; // empty until known
        bool        root     = false;
        bool        known    = false; // the name and description have arrived
        bool        selected = false; // the link is in the selection
        bool        editable = false; // the link may be modified (classic's Links tab greys it otherwise)
    };
    struct Face
    {
        int      index = 0;   // the texture entry (the window says it as "Face <index + 1>")
        LLUUID   texture;     // its base texture: PBR base colour or Blinn-Phong diffuse (the thumbnail)
        LLUUID   material;    // the PBR material (null: Blinn-Phong); its name is the row's texture name
        LLColor4 colour;      // the face's colour, or the PBR base colour factor (sRGB)
        bool     pbr      = false;
        bool     pending  = false; // a PBR material whose asset is still loading (its alpha mode unknown)
        bool     selected = false; // the face is selected (the Face tool's selection)
        int      alpha    = 0;     // LLMaterial's diffuse alpha mode (PBR's blend and mask read the same: 0 none, 1, 2)
    };

    // The selection's linkset, the root first; seated avatars are not links. Fills names from the selection and asks for
    // the missing ones (rate-limited).
    static std::vector<Link> links();
    // The link whose faces the tab lists: `clicked` while it is still selected, else the first selected part when parts
    // or faces are selected one by one, else the root (classic's Links tab).
    static LLUUID            facesLink(const LLUUID& clicked);
    static std::vector<Face> faces(const LLUUID& link);

    // Select one link (Edit linked turned on first, as a click on a part does with it on), or one face of a link (with
    // the Face tool); both through SLObjectEdit::selectPart.
    static void selectLink(const LLUUID& link);
    static void selectFace(const LLUUID& link, int face);
    static bool selectable(LLViewerObject* object); // classic's Links tab: alive, and RLVa allows editing it

    // Link and Unlink: classic's (the last object selected becomes the root; classic's notifications on failure).
    static bool canLink();
    static bool canUnlink();
    static void link();
    static void unlink();

    // ---- the names (shared with classic's Links tab, LLPanelObjectLinks) ----
    // Keeps the selection's names (its nodes that have their properties); `changed` gets the ids whose name moved.
    static void harvestNames(std::vector<LLUUID>* changed = nullptr);
    static bool name(const LLUUID& id, std::string& outName, std::string& outDesc);
    // Asks for the names of `ids` not known, not asked yet and not selected (the selection's reply brings those).
    static void requestNames(const std::vector<LLUUID>& ids);
    // An ObjectPropertiesFamily reply: true if it answers one of the requests above (the name is kept then).
    static bool nameArrived(const LLUUID& id, const std::string& gotName, const std::string& gotDesc);
    static U32  namesVersion(); // moves whenever a kept name changes
};
