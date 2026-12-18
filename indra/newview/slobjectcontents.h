// #703 The Content model (decision 29, board 33e): one object's contents for the new interface's Edit window, read and
// changed the way classic Edit's Content tab does (LLPanelContents, LLPanelObjectInventory and its task-inventory
// bridges). It listens to the object's inventory (LLVOInventoryListener) and asks for it only when the object changes
// or its inventory is dirty, never on a timer; classic's New script is its newScript() (llpanelcontents.cpp calls it).
#pragma once

#include "indra_constants.h"
#include "llinventory.h"
#include "llui.h" // EDragAndDropType
#include "lluuid.h"
#include "llvoinventorylistener.h"
#include "stdtypes.h"

#include <map>
#include <set>
#include <string>
#include <vector>

class LLViewerObject;

class SLObjectContents : public LLVOInventoryListener
{
public:
    struct Row
    {
        LLUUID      id;
        std::string name, kind; // kind: the classic inventory filter's type words, singular ("notecard", "script")
        std::string icon;       // the classic inventory icon's name (Inventory's rows show the same)
        bool        script  = false;
        bool        running = false;
        bool        known   = false; // the script's running state has been told (ScriptRunningReply)
        bool        folder  = false;
        bool        noCopy = false, noModify = false, noTransfer = false; // what we may not do with it (classic's name suffixes)
    };

    SLObjectContents();
    ~SLObjectContents() override;

    // Follows `object` (the selection's one object; null: none). Re-registers when the object changes, and asks for
    // its inventory only then, when it was never had, or when classic's checks say it changed (dirty, a new serial).
    void watch(LLViewerObject* object);
    const LLUUID&           task() const { return mTask; }
    bool                    known() const { return mKnown; } // the inventory has arrived (else: loading)
    const std::vector<Row>& rows() const { return mRows; }
    U32                     version() const { return mVersion; } // moves whenever rows() changes
    int                     running() const;                       // the scripts told running

    // Classic's sends.
    static void newScript();    // LLPanelContents::onClickNewScript's body (classic calls this)
    static bool canNewScript(); // classic's enable rule for its New script button (LLPanelContents::getState)
    static void resetScripts(); // Tools.SelectedScriptAction "reset" (classic's Reset all scripts button)
    static bool canResetScripts();
    static void permissions();  // classic's Permissions button: the bulk permissions floater
    static bool canPermissions();

    // An item: what classic's task-inventory bridges do with it (llpanelobjectinventory.cpp).
    bool offersOpen(const LLUUID& item) const; // the bridge's menu lists Open (LLTaskSoundBridge's does not: Play)
    bool canOpen(const LLUUID& item) const;    // ... and does not grey it (RLVa)
    void open(const LLUUID& item);            // the bridge's openItem
    void properties(const LLUUID& item);      // LLTaskInvFVBridge::showProperties
    bool canPlay(const LLUUID& item) const;   // a sound: LLTaskSoundBridge's Play
    void play(const LLUUID& item);
    bool canRemove(const LLUUID& item) const; // LLTaskInvFVBridge::isItemRemovable
    bool canRename(const LLUUID& item) const; // LLTaskInvFVBridge::isItemRenameable
    void rename(const LLUUID& item, const std::string& name); // LLTaskInvFVBridge::renameItem
    void remove(const LLUUID& item);          // the menu's Delete: classic's confirmation first, then removeItem
    void remove(const std::vector<LLUUID>& items); // several at once, under one confirmation
    // An item dragged from Inventory over the list (drop false) or let go (drop true): the task root's
    // LLTaskCategoryBridge::dragOrDrop. Scripts land running unless Ctrl is held.
    bool drop(EDragAndDropType type, void* cargo, MASK mask, bool drop);

    // LLLiveLSLEditor::processScriptRunningReply's answer, for every open model (ssNewUIScriptRunningReply passes it on).
    static void scriptRunningReply(const LLUUID& object, const LLUUID& item, bool running);

    // the bridge's removeItem, for an item of an object found again by its id (the confirmation's callback)
    static void removeFrom(const LLUUID& task, const LLUUID& item);

private:
    void inventoryChanged(LLViewerObject* object, LLInventoryObject::object_list_t* inventory, S32 serial, void* data) override;
    void clear();
    void read(LLViewerObject* object);
    void askRunning(LLViewerObject* object);
    LLViewerObject* object() const;

    LLUUID                 mTask, mAttachment;
    const LLViewerObject*  mWatched = nullptr; // compared only, never followed (the object may be gone)
    std::vector<Row>       mRows;
    std::map<LLUUID, bool> mRunning; // what each script was told to be
    std::set<LLUUID>       mAsked;   // the scripts asked for their running state (once each per object)
    LLUUID mAskedFor; // the object mRunning and mAsked belong to
    S32                    mAskedSerial[2] = { -1, -1 }; // the selection node's and the object's serial last asked for
    bool                   mKnown   = false;
    U32                    mVersion = 0;
    U32                    mSeenLocal = 0; // the removals here already read
};
