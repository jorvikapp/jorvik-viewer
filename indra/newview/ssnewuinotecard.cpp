// #703 The notecard window in the new interface (board 28b): the window that opens when a notecard is opened, yours
// from inventory or one in an object's contents (the classic preview_notecard, LLPreviewNotecard), one window per
// notecard on the window framework (ssnewuiwindow.h), routed from the classic floater (ssnewuiwindowroute.h). Its
// document and model are ssnewuinotecardview.h, the editor ssnewuicodeeditor.h in wrap mode.
//
// What opens (the design owner's rulings, 2026-12-06): a notecard in your inventory with something in it opens for
// reading (a reading size, no box; Edit at the bottom right when it may change); a new, empty one and one in an
// object open in the editor; one that may not change reads only (in an object: Keep a copy).
//
// Behaviour is the classic preview's (llpreviewnotecard.cpp), through the same calls:
//  - loading: copy (or a god) loads the asset, through the object's region for one in an object (getInvItemAsset);
//    no copy: "not allowed"; an object gone: its words; an object whose contents are still coming: asked for, and
//    loaded when the item is there. "Linden text version" assets go through the classic text editor's import (the
//    embedded items, LLNotecard), others are plain text. The load's failures are the classic notices
//    (NotecardMissing, NotecardNoPermissions, UnableToLoadNotecard).
//  - the embedded items: an unseen classic LLViewerTextEditor keeps them (import, export, opening one as a click on
//    it does: a landmark teleports or shows, a texture previews, others are copied to inventory first); in the text
//    each is a chip with its name and icon. Dropping an item from inventory puts it in at the caret (only items whose
//    next owner may copy, modify and transfer them, as classic).
//  - saving: only when changed, the UpdateNotecardAgentInventory / UpdateNotecardTaskInventory upload
//    (LLBufferedAssetUploadInfo) of the classic export; the saved point at once; a notecard with items is loaded again
//    after (the server may change its items, as classic); a failure is the footer's word.
//  - Delete (the more menu, asked first: DeleteNotecard): yours goes to the trash, an object's is removed from it.
//  - the unsaved-changes question in the window (decision 26).
// No "Open classic notecard" row (a window Inventory opens: sswhere::subWindow); the classic preview stays reachable with the new interface off.
#include "llviewerprecompiledheaders.h"

#include "ssnewui.h"
#include "ssnewuiwindow.h"
#include "ssnewuiwindowkinds.h"
#include "ssnewuicodeeditor.h"
#include "ssnewuicodefind.h"
#include "ssnewuinotecardview.h"
#include "ssnewuiavatarnames.h"
#include "ssnewuifieldfocus.h"
#include "ssnewuipreviewrules.h"

#include "llagent.h"
#include "llappviewer.h"
#include "llassetstorage.h"
#include "llavataractions.h"
#include "llavatarnamecache.h"
#include "llcallbacklist.h"
#include "llenvironment.h"
#include "llexternaleditor.h"
#include "llfile.h"
#include "llfilesystem.h"
#include "llfloaterreg.h"
#include "llinventorydefines.h"
#include "llinventoryicon.h"
#include "llinventorymodel.h"
#include "llmd5.h"
#include "llnotecard.h"
#include "llnotificationsutil.h"
#include "llpreview.h"
#include "llpreviewnotecard.h"
#include "llpreviewscript.h" // LLLiveLSLFile
#include "lltooldraganddrop.h"
#include "lltrans.h"
#include "lluictrlfactory.h"
#include "llurlaction.h"
#include "llurlmatch.h"
#include "llurlregistry.h"
#include "llviewerassetupload.h"
#include "llviewercontrol.h"
#include "llviewerinventory.h"
#include "llviewerobject.h"
#include "llviewerobjectlist.h"
#include "llviewerregion.h"
#include "llviewertexteditor.h"
#include "rlvhandler.h"
#include "rlvlocks.h"
#include "slkeycommands.h"

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>

#include <memory>
#include <unordered_map>

namespace
{
constexpr char kKind[]        = "notecard";
constexpr F64  kRefreshPeriod = 0.25;
constexpr size_t kMaxBytes    = LLNotecard::MAX_SIZE; // (the classic editor's max_length)

std::string word(const char* name) { return LLTrans::getString(name); }

std::string argFor(const LLUUID& item, const LLUUID& object)
{
    return object.isNull() ? item.asString() : item.asString() + ":" + object.asString();
}
void parseArg(const std::string& arg, LLUUID& item, LLUUID& object)
{
    const size_t colon = arg.find(':');
    item.set(arg.substr(0, colon), false);
    object.setNull();
    if (colon != std::string::npos)
        object.set(arg.substr(colon + 1), false);
}

class NotecardWindow;
NotecardWindow* findNotecard(const LLUUID& item, const LLUUID& object);

class NotecardWindow : public SSNewUIWindow
{
public:
    NotecardWindow(const LLUUID& item, const LLUUID& object)
        : mItem(item), mObject(object), mEd(ssedit::Mode::Prose, kMaxBytes)
    {
        mSelf            = std::make_shared<NotecardWindow*>(this);
        mV.w.find        = word("NewUIScriptFind");
        mV.w.replaceWith = word("NewUIScriptReplaceWith");
        mV.w.replace     = word("NewUIScriptReplace");
        mV.w.all         = word("NewUIScriptReplaceAll");
        mV.w.save        = word("NewUIScriptSave");
        mV.w.external    = word("NewUIScriptExternal");
        mV.w.edit        = word("NewUINotecardEdit");
        mV.w.keepCopy    = word("NewUINotecardKeepCopy");
        mV.w.loading     = word("NewUINotecardLoading");
        mV.w.descHint    = word("NewUIPreviewDescHint");
        mV.by            = word("NewUINotecardBy");
        mV.ed.gutter     = false;
        mV.ed.wrap       = true;
        mEd.setWrap(true, false);
        mEd.setCompletion(false);
        mEd.onChange  = [this]() { onEdited(); };
        mEd.onContext = [this](float x, float y) { contextMenu(x, y); };
        mEd.itemLabel = [this](char32_t c) { return itemLabel(c); };
        mEd.itemStyle = [this](char32_t c) { return itemStyle(c); };
        mEd.onItem    = [this](char32_t c) { openItem(c); };
        mEd.findLinks = [this](const std::u32string& l, std::vector<sscodepaint::LinkRun>& out)
        {
            const Links& k = linksOf(l);
            out.insert(out.end(), k.cols.begin(), k.cols.end());
        };
        mEd.onLink = [this](ssedit::Pos p) { openLink(p); };
        mFind.noMatches = word("NewUIScriptNoMatches");
        mFind.onEdited  = [this]() { onEdited(); };

        // the unseen classic editor that keeps the embedded items (floater_preview_notecard.xml's "Notecard Editor")
        LLViewerTextEditor::Params p;
        p.name("ss_notecard_items");
        p.rect(LLRect(0, 100, 100, 0));
        p.max_text_length(S32(kMaxBytes));
        p.embedded_items(true);
        p.visible(false);
        mItems = LLUICtrlFactory::create<LLViewerTextEditor>(p);
        if (mItems)
            mItems->setNotecardInfo(mItem, mObject, LLUUID::null);
    }
    ~NotecardWindow() override
    {
        mSelf.reset();
        delete mItems;
    }

    const LLUUID& itemId() const { return mItem; }
    const LLUUID& objectId() const { return mObject; }
    bool          mForceClose = false;

    const char* rml() const override
    {
        static const std::string doc = ssnotecardv::notecardRml();
        return doc.c_str();
    }
    const char* model() const override { return "notecard"; }
    bool        bind(Rml::DataModelConstructor& m) override
    {
        if (mEvents.empty())
            addEvents();
        return ssnotecardv::bind(m, mV, mEvents.dispatcher());
    }

    bool sync(F64 now) override
    {
        if (mClosed)
            return false;
        if (!mStarted)
        {
            mStarted = true;
            load();
        }
        if (now >= mNextRefresh)
        {
            mNextRefresh = now + kRefreshPeriod;
            if (mWaitingForObject)
                retryInObject();
            refresh();
        }
        if (mV.descEdit) // (a letter the classic field would refuse never gets in)
        {
            const std::string clean = sspreview::cleanDescription(mV.desc);
            if (clean != mV.desc)
                set(mV.desc, clean, "desc");
        }
        mEd.sync(*this, now, mV.ed);
        return false;
    }

    bool onFieldKey(Rml::Element* field, KEY key, MASK mask) override
    {
        if (commandKey(key, mask))
            return true;
        if (SSCodeEditor::isEditor(field))
        {
            if (key == KEY_ESCAPE && mask == MASK_NONE && mV.findOn)
            {
                mFind.close();
                return true;
            }
            return mEd.key(key, mask);
        }
        if (field && field->GetId() == "scfind")
        {
            if ((key == KEY_RETURN || key == KEY_PAD_RETURN) && !(mask & (MASK_CONTROL | MASK_ALT)))
            {
                mFind.step((mask & MASK_SHIFT) ? -1 : 1);
                return true;
            }
            if (key == KEY_ESCAPE && mask == MASK_NONE)
            {
                mFind.close();
                return true;
            }
        }
        if (field && field->GetId() == "ncdesc" && key == KEY_ESCAPE && mask == MASK_NONE)
        {
            // Esc leaves the field as it was saved (the classic editor's revert)
            if (const LLViewerInventoryItem* i = item())
                set(mV.desc, i->getDescription(), "desc");
            ssnewui::leaveField(field);
            return true;
        }
        if (field && field->GetId() == "screplace" && (key == KEY_RETURN || key == KEY_PAD_RETURN) && mask == MASK_NONE)
        {
            mFind.replaceOne();
            return true;
        }
        return false;
    }
    bool onKey(KEY key, MASK mask) override { return commandKey(key, mask); }
    bool onCommandKey(KEY key, MASK mask) override { return commandKey(key, mask); } // (before the menus: Ctrl+S)
    bool onReturn(Rml::Element* field, MASK) override
    {
        if (!field || field->GetId() != "ncdesc")
            return false;
        commitDescription(); // (classic commits on Enter)
        ssnewui::leaveField(field);
        return true;
    }

    bool closeRequested() override
    {
        if (asking())
            return false;
        if (mForceClose || !hasChanged())
            return true;
        const std::weak_ptr<NotecardWindow*> self = mSelf;
        ask(ssnewui::unsavedQuestion(title, [self](S32 option)
        {
            const std::shared_ptr<NotecardWindow*> alive = self.lock();
            if (!alive)
            {
                if (option == 2)
                    LLAppViewer::instance()->abortQuit();
                return;
            }
            NotecardWindow* w = *alive;
            switch (option)
            {
                case 0: // Save, then close
                    w->save(true);
                    break;
                case 1: // Don't Save
                    w->mForceClose = true;
                    SSNewUIWindows::instance().close(w);
                    break;
                default:
                    LLAppViewer::instance()->abortQuit();
                    break;
            }
        }));
        return false;
    }
    void onClosed() override
    {
        mClosed = true;
        mLiveFile.reset(); // (its temporary file goes with it)
    }

    std::vector<WhereRow> whereRows() override
    {
        std::vector<WhereRow> rows;
        auto add = [&](const char* name, bool on, std::function<void()> run, bool line = false, bool bad = false)
        {
            WhereRow r;
            r.label     = word(name);
            r.off       = !on;
            r.lineAbove = line;
            r.bad       = bad;
            r.run       = on ? std::move(run) : std::function<void()>([] {});
            rows.push_back(std::move(r));
        };
        const std::weak_ptr<NotecardWindow*> self = mSelf;
        auto call = [self](void (NotecardWindow::*f)())
        {
            return [self, f]()
            {
                if (const std::shared_ptr<NotecardWindow*> alive = self.lock())
                    ((*alive)->*f)();
            };
        };
        const bool shown = !mV.loading && mV.note.empty() && mHasData;
        if (!mV.reading)
        {
            add("NewUIScriptSaveRow", hasChanged() && canSave(), call(&NotecardWindow::saveNow));
            add("NewUIScriptRevert", mEd.buffer().modified() && !mEd.readOnly(), call(&NotecardWindow::revert));
        }
        add("NewUIScriptFindRow", shown, call(&NotecardWindow::openFind), !mV.reading);
        add("NewUIScriptExternal", canOpenExternal(), call(&NotecardWindow::openExternal));
        add("NewUINotecardDelete", canDelete(), call(&NotecardWindow::askDelete), true, true);
        return rows;
    }

    // An item dragged from inventory onto the text (LLViewerTextEditor::handleDragAndDrop): put in where it is dropped.
    void inventoryDropAt(Rml::Element* hover, MASK, bool drop, EDragAndDropType type, void* cargo, EAcceptance* accept,
                         std::string& tooltip) override
    {
        *accept = ACCEPT_NO;
        bool overText = false;
        for (Rml::Element* e = hover; e && e != doc; e = e->GetParentNode())
            overText |= SSCodeEditor::isEditor(e);
        if (!overText || !mItems || mV.reading || mEd.readOnly() || !mHasData)
            return;
        if (LLToolDragAndDrop::getInstance()->getSource() == LLToolDragAndDrop::SOURCE_NOTECARD)
            return; // (items in a notecard must be in inventory to be verified, as classic)
        bool supported = false;
        switch (type)
        {
            case DAD_SETTINGS:
                supported = LLEnvironment::instance().isExtendedEnvironmentEnabled();
                if (!supported && tooltip.empty())
                    tooltip = LLTrans::getString("TooltipNotecardNotAllowedTypeDrop");
                break;
            case DAD_CALLINGCARD:
            case DAD_TEXTURE:
            case DAD_SOUND:
            case DAD_LANDMARK:
            case DAD_SCRIPT:
            case DAD_CLOTHING:
            case DAD_OBJECT:
            case DAD_NOTECARD:
            case DAD_BODYPART:
            case DAD_ANIMATION:
            case DAD_GESTURE:
            case DAD_MESH:
            case DAD_MATERIAL: supported = true; break;
            default: break;
        }
        LLInventoryItem* item = static_cast<LLInventoryItem*>(cargo);
        if (!item || !supported)
            return;
        if ((item->getPermissions().getMaskNextOwner() & PERM_ITEM_UNRESTRICTED) != PERM_ITEM_UNRESTRICTED)
        {
            if (tooltip.empty())
                tooltip = LLTrans::getString("TooltipNotecardOwnerRestrictedDrop");
            return;
        }
        *accept = ACCEPT_YES_COPY_MULTI;
        if (!drop)
            return;
        const llwchar wc = mItems->embedNewItem(item);
        if (!wc)
            return;
        ssedit::Buffer& b = mEd.buffer();
        ssedit::Pos     p = b.cursor();
        mEd.pointerPos(*this, p); // (the caret's place when the pointer's is not known)
        if (b.replace(ssedit::Range{ p, p }, std::u32string(1, char32_t(wc))))
            onEdited();
        mEd.focus(*this);
    }

    static NotecardWindow* of(SSNewUIWindow* w) { return w && w->kind == kKind ? dynamic_cast<NotecardWindow*>(w) : nullptr; }

    // ---- saving (LLPreviewNotecard::saveIfNeeded) ----
    void save(bool closeAfter)
    {
        mCloseAfterSave = closeAfter;
        if (!hasChanged())
        {
            if (closeAfter)
                finishClose();
            return;
        }
        if (!canSave() || !mItems)
            return;
        mItems->setWText(utf8str_to_wstring(mEd.buffer().text()));
        std::string buffer;
        if (!mItems->exportBuffer(buffer))
            return;
        LLViewerRegion* region = gAgent.getRegion();
        const std::string agentUrl = region ? region->getCapability("UpdateNotecardAgentInventory") : std::string();
        const std::string taskUrl  = region ? region->getCapability("UpdateNotecardTaskInventory") : std::string();
        if (agentUrl.empty() || taskUrl.empty())
        {
            setStatus(word("NewUINotecardCannotSave"), true);
            return;
        }
        const std::weak_ptr<NotecardWindow*> self = mSelf;
        auto failed = [self](LLUUID, LLUUID, LLSD, std::string reason) -> bool
        {
            const std::shared_ptr<NotecardWindow*> alive = self.lock();
            if (!alive)
                return false;
            (*alive)->uploadFailed(reason);
            return true;
        };
        LLResourceUploadInfo::ptr_t info;
        std::string url;
        if (mObject.isNull())
        {
            info = std::make_shared<LLBufferedAssetUploadInfo>(mItem, LLAssetType::AT_NOTECARD, buffer,
                [self](LLUUID, LLUUID newAsset, LLUUID newItem, LLSD)
                {
                    if (const std::shared_ptr<NotecardWindow*> alive = self.lock())
                        (*alive)->uploaded(newAsset, newItem);
                },
                failed);
            url = agentUrl;
        }
        else
        {
            LLViewerObject* o = gObjectList.findObject(mObject);
            if (!o)
            {
                setStatus(word("NewUINotecardOutOfRange"), true);
                return;
            }
            if (rlv_handler_t::isEnabled() && gRlvAttachmentLocks.isLockedAttachment(o->getRootEdit()))
            {
                RlvUtil::notifyBlockedGeneric();
                return;
            }
            info = std::make_shared<LLBufferedAssetUploadInfo>(mObject, mItem, LLAssetType::AT_NOTECARD, buffer,
                [self](LLUUID, LLUUID, LLUUID newAsset, LLSD)
                {
                    if (const std::shared_ptr<NotecardWindow*> alive = self.lock())
                        (*alive)->uploaded(newAsset, LLUUID::null);
                },
                failed);
            url = taskUrl;
        }
        if (!LLViewerAssetUpload::CheckAdmission(LLViewerAssetUpload::EnqueueInventoryUpload(url, info)))
            return;
        mEd.buffer().markSaved();
        mSaving = true;
        ++mPending;
        setStatus(word("NewUINotecardSaving"), false);
        refresh();
    }

private:
    // ---- the document's events ----
    void addEvents()
    {
        mEd.addEvents(mEvents, *this); // (the editor's own: ce*)
        mEvents.onLeft("save", [this](Rml::Event&, const ssparts::EvArgs&) { saveNow(); });
        mEvents.onLeft("external", [this](Rml::Event&, const ssparts::EvArgs&) { openExternal(); });
        mEvents.on("descDone", [this](Rml::Event&, const ssparts::EvArgs&) { commitDescription(); });
        mEvents.onLeft("edit", [this](Rml::Event&, const ssparts::EvArgs&) { startEditing(); });
        mEvents.onLeft("keep", [this](Rml::Event&, const ssparts::EvArgs&) { keepCopy(); });
        mEvents.onLeft("creator", [this](Rml::Event&, const ssparts::EvArgs&)
                       {
                           if (mCreator.notNull())
                               LLAvatarActions::showProfile(mCreator);
                       });
        mEvents.on("findType", [this](Rml::Event&, const ssparts::EvArgs&) { mFind.changed(); });
        mEvents.onLeft("findPrev", [this](Rml::Event&, const ssparts::EvArgs&) { mFind.step(-1); });
        mEvents.onLeft("findNext", [this](Rml::Event&, const ssparts::EvArgs&) { mFind.step(1); });
        mEvents.onLeft("replace", [this](Rml::Event&, const ssparts::EvArgs&) { mFind.replaceOne(); });
        mEvents.onLeft("replaceAll", [this](Rml::Event&, const ssparts::EvArgs&) { mFind.replaceAll(); });
        mEvents.onLeft("findClose", [this](Rml::Event&, const ssparts::EvArgs&) { mFind.close(); });
        mEvents.guard([this](Rml::Event&) { return !mClosed; });
    }

    template <typename T> void set(T& field, const T& value, const char* variable)
    {
        if (field == value)
            return;
        field = value;
        dirty(variable);
    }

    // Save (Ctrl+S, LLPreviewNotecard::handleKeyHere) and Find (the person's find_in_floater key).
    bool commandKey(KEY key, MASK mask)
    {
        if (key == 'S' && (mask & MASK_CONTROL) && !(mask & (MASK_ALT | MASK_SHIFT)))
        {
            saveNow();
            return true;
        }
        if (SLKeyCommands::instance().matches("find_in_floater", key, mask))
        {
            openFind();
            return true;
        }
        return false;
    }

    // ---- the item and the object ----
    const LLViewerInventoryItem* item() const
    {
        if (mObject.isNull())
            return gInventory.getItem(mItem);
        LLViewerObject* o = gObjectList.findObject(mObject);
        return o ? dynamic_cast<LLViewerInventoryItem*>(o->getInventoryObject(mItem)) : nullptr;
    }
    bool hasChanged() const { return mEd.buffer().modified() && mHasData; }
    bool canSave() const { return mModifiable && mHasData && !mSaving; }
    bool canDelete() const
    {
        const LLViewerInventoryItem* i = item();
        if (!i)
            return false;
        const bool library = mObject.isNull() && gInventory.isObjectDescendentOf(mItem, gInventory.getLibraryRootFolderID());
        const bool owner   = gAgent.allowOperation(PERM_OWNER, i->getPermissions(), GP_OBJECT_MANIPULATE);
        return !library && (LLPreview::canModify(mObject, i) || owner);
    }

    // ---- loading (LLPreviewNotecard::loadAsset) ----
    void load()
    {
        mHasData    = false;
        mModifiable = false;
        mWaitingForObject = false;
        setLoading(true);
        const LLViewerInventoryItem* i = item();
        if (!i)
        {
            if (mObject.notNull())
            {
                LLViewerObject* o = gObjectList.findObject(mObject);
                if (o && (o->isInventoryPending() || o->isInventoryDirty()))
                {
                    // its contents are still coming: asked for, and loaded when the item is there (inventoryChanged)
                    if (o->isInventoryDirty())
                        o->requestInventory();
                    mWaitingForObject = true;
                    return;
                }
                showNote(word(o ? "NewUINotecardNotFound" : "NewUINotecardOutOfRange"));
                return;
            }
            showNote(word("NewUINotecardNotFound"));
            return;
        }
        mCreator = i->getCreatorUUID();
        LLAvatarNameCache::get(mCreator, [self = std::weak_ptr<NotecardWindow*>(mSelf)](const LLUUID&, const LLAvatarName& name)
                               {
                                   if (const std::shared_ptr<NotecardWindow*> alive = self.lock())
                                       (*alive)->setCreator(ssnewui::newuiAvatarName(name, gSavedSettings.getBOOL("UINewShowUsernames")));
                               });
        const bool copy = gAgent.allowOperation(PERM_COPY, i->getPermissions(), GP_OBJECT_MANIPULATE);
        mModifiable     = LLPreview::canModify(mObject, i);
        if (!copy && !gAgent.isGodlike())
        {
            showNote(word("NewUINotecardNotAllowed"));
            return;
        }
        if (i->getAssetUUID().isNull())
        {
            loaded(LLWString()); // (a new notecard: nothing in it yet)
            return;
        }
        LLHost host;
        if (mObject.notNull())
        {
            LLViewerObject* o = gObjectList.findObject(mObject);
            if (!o || !o->getRegion())
            {
                showNote(word("NewUINotecardOutOfRange"));
                return;
            }
            host = o->getRegion()->getHost();
        }
        gAssetStorage->getInvItemAsset(host, gAgent.getID(), gAgent.getSessionID(), i->getPermissions().getOwner(), mObject, i->getUUID(),
                                       i->getAssetUUID(), i->getType(), &NotecardWindow::onLoaded, new std::weak_ptr<NotecardWindow*>(mSelf),
                                       true);
    }

    void retryInObject()
    {
        LLViewerObject* o = gObjectList.findObject(mObject);
        if (!o)
        {
            mWaitingForObject = false;
            showNote(word("NewUINotecardOutOfRange"));
            return;
        }
        if (o->isInventoryPending())
            return;
        if (item())
            load();
        else if (!o->isInventoryDirty())
        {
            mWaitingForObject = false;
            showNote(word("NewUINotecardNotFound"));
        }
    }

    static void onLoaded(const LLUUID& asset, LLAssetType::EType type, void* data, S32 status, LLExtStat)
    {
        std::unique_ptr<std::weak_ptr<NotecardWindow*>> self(static_cast<std::weak_ptr<NotecardWindow*>*>(data));
        const std::shared_ptr<NotecardWindow*> alive = self ? self->lock() : nullptr;
        if (!alive)
            return;
        NotecardWindow* w = *alive;
        if (status != LL_ERR_NOERR)
        {
            if (status == LL_ERR_ASSET_REQUEST_NOT_IN_DATABASE || status == LL_ERR_FILE_EMPTY)
                LLNotificationsUtil::add("NotecardMissing");
            else if (status == LL_ERR_INSUFFICIENT_PERMISSIONS)
                LLNotificationsUtil::add("NotecardNoPermissions");
            else
                LLNotificationsUtil::add("UnableToLoadNotecard");
            LL_WARNS("RmlUi") << "Notecard window: problem loading the notecard: " << status << LL_ENDL;
            w->showNote(word("NewUINotecardLoadFailed"));
            return;
        }
        LLFileSystem file(asset, type, LLFileSystem::READ);
        const S32 length = file.getSize();
        std::vector<char> buffer(size_t(std::max(0, length)) + 1, 0);
        if (length > 0)
            file.read(reinterpret_cast<U8*>(buffer.data()), length);
        if (!w->mItems)
            return;
        if (length > 19 && !strncmp(buffer.data(), "Linden text version", 19))
        {
            if (!w->mItems->importBuffer(buffer.data(), length + 1))
                LL_WARNS("RmlUi") << "Notecard window: problem importing the notecard" << LL_ENDL;
        }
        else
            w->mItems->setText(LLStringExplicit(buffer.data())); // (version 0: just text)
        w->loaded(w->mItems->getWText());
    }

    void loaded(const LLWString& text)
    {
        mEd.setText(wstring_to_utf8str(text));
        mHasData = true;
        setLoading(false);
        if (mItems && text.empty())
            mItems->setText(LLStringUtil::null);
        // reading: yours, with something in it (and any that may not change); else the editor. Loaded again after a
        // save: as it was, the caret where it was.
        const bool read = !mModifiable || (!mReloadKeepsEditing && mObject.isNull() && !text.empty());
        setReading(read);
        if (mReloadKeepsEditing)
            mEd.goTo(mEd.buffer().clamp(mReloadCursor));
        mReloadKeepsEditing = false;
        refresh();
        if (!read)
            mEd.focus(*this);
        // (LLPreviewNotecard::syncExternal: the external editor's file follows a load)
        if (mLiveFile)
        {
            mLiveFile->ignoreNextUpdate();
            writeFile(mLiveFile->filename());
        }
    }

    void setReading(bool on)
    {
        set(mV.reading, on, "reading");
        set(mV.ed.reading, on, "ceRead");
        mEd.setWrap(true, on);
        mEd.setReadOnly(on || !mModifiable);
        set(mV.replaceOn, !on && mModifiable, "replaceOn");
    }
    void startEditing()
    {
        if (!mModifiable || !mHasData)
            return;
        setReading(false);
        refresh();
        mEd.focus(*this);
    }

    void setLoading(bool on)
    {
        set(mV.loading, on, "loading");
        if (on)
            set(mV.note, std::string(), "note");
    }
    void showNote(const std::string& text)
    {
        mHasData = false;
        set(mV.loading, false, "loading");
        set(mV.note, text, "note");
        mEd.setReadOnly(true);
        setReading(true);
        refresh();
    }
    void setCreator(const std::string& name)
    {
        set(mV.creator, name, "creator");
        set(mV.creatorOn, mCreator.notNull(), "creatorOn");
    }
    void setStatus(const std::string& text, bool bad)
    {
        set(mV.status, text, "status");
        set(mV.statusBad, bad, "statusBad");
    }

    // ---- what shows, 4x a second ----
    void refresh()
    {
        const LLViewerInventoryItem* i = item();
        const std::string name = i ? i->getName() : (title.empty() ? word("NewUINotecardTitle") : title);
        if (name != title)
            setTitle(name);
        // (out of range is said in the body's note; read only is said nowhere else)
        std::string status;
        if (mHasData && !mModifiable && !(mObject.notNull() && !gObjectList.findObject(mObject)))
            status = word("NewUINotecardReadOnly");
        if (status != wstatus)
            setHeadStatus(status);
        set(mV.editOn, mV.reading && mHasData && mModifiable, "editOn");
        set(mV.keepOn, mV.reading && mHasData && !mModifiable && mObject.notNull() && i &&
                           gAgent.allowOperation(PERM_COPY, i->getPermissions(), GP_OBJECT_MANIPULATE), "keepOn");
        set(mV.saveOn, hasChanged() && canSave(), "saveOn");
        set(mV.extOn, canOpenExternal(), "extOn");
        // the description (LLPreview::refreshFromItem): editable as classic allows, its text unless it is being typed
        set(mV.descEdit, i != nullptr && mHasData && mModifiable, "descEdit");
        if (i && !descFocused() && i->getDescription() != mV.desc)
            set(mV.desc, i->getDescription(), "desc");
        // the size against the limit (the text's bytes, as the editor counts them)
        LLStringUtil::format_map_t args;
        args["[BYTES]"] = std::to_string(mEd.buffer().bytes());
        set(mV.size, LLTrans::getString("NewUINotecardSize", args), "ncSize");
        set(mV.sizeBad, mEd.buffer().bytes() * 100 >= kMaxBytes * 95, "ncSizeBad");
    }

    void onEdited()
    {
        if (!mV.status.empty() && !mSaving)
            setStatus(std::string(), false);
        refresh();
    }

    void saveNow() { save(false); }

    void uploaded(const LLUUID& newAsset, const LLUUID& newItem)
    {
        --mPending;
        mSaving = mPending > 0;
        setStatus(word("NewUINotecardSaved"), false);
        if (newItem.notNull() && newItem != mItem)
        {
            mItem = newItem; // (the server made a new item: the window is that one's now)
            arg   = argFor(mItem, mObject);
        }
        if (mItems && mItems->hasEmbeddedInventory())
        {
            // the server may have changed the items: the notecard loaded again (classic's *HACK)
            LLFileSystem::removeFile(newAsset, LLAssetType::AT_NOTECARD);
            mItems->setNotecardInfo(mItem, mObject, LLUUID::null);
            if (!mCloseAfterSave)
            {
                mReloadKeepsEditing = !mV.reading;
                mReloadCursor       = mEd.buffer().cursor();
                load();
            }
        }
        refresh();
        if (mCloseAfterSave)
            finishClose();
    }
    void uploadFailed(const std::string& reason)
    {
        --mPending;
        mSaving         = mPending > 0;
        mCloseAfterSave = false;
        mEd.buffer().markUnsaved(); // (still to be saved: closing asks)
        LLStringUtil::format_map_t args;
        args["[REASON]"] = reason;
        setStatus(LLTrans::getString("NewUINotecardSaveFailed", args), true);
        refresh();
    }
    void finishClose()
    {
        mForceClose = true;
        doOnIdleOneTime([self = std::weak_ptr<NotecardWindow*>(mSelf)]()
        {
            if (const std::shared_ptr<NotecardWindow*> alive = self.lock())
                SSNewUIWindows::instance().close(*alive);
        });
    }

    void revert()
    {
        while (mEd.buffer().modified() && mEd.buffer().canUndo())
            mEd.undo();
        refresh();
    }

    // ---- the external editor (LLPreviewNotecard::openInExternalEditor) ----
    std::string tmpFileName() const
    {
        // the object's and the item's ids hashed (LLPreviewNotecard::getTmpFileName)
        const std::string id = mObject.asString() + "_" + mItem.asString();
        char hash[33];
        LLMD5 md5(reinterpret_cast<const U8*>(id.c_str()));
        md5.hex_digest(hash);
        return std::string(LLFile::tmpdir()) + "sl_notecard_" + hash + ".txt";
    }
    bool writeFile(const std::string& path) const
    {
        LLFILE* fp = LLFile::fopen(path, "wb");
        if (!fp)
        {
            LL_WARNS("RmlUi") << "Notecard: unable to write " << path << LL_ENDL;
            return false;
        }
        std::string text = mEd.buffer().text();
        if (text.empty())
            text = " "; // (as classic writes an empty notecard)
        fputs(text.c_str(), fp);
        fclose(fp);
        return true;
    }
    bool canOpenExternal() const { return !mV.loading && mV.note.empty() && mHasData && mModifiable && !mEd.readOnly() && !mSaving; }
    void openExternal()
    {
        if (!canOpenExternal())
            return;
        if (mV.reading)
            startEditing();
        mLiveFile.reset(); // (classic starts over each time)
        const std::string path = tmpFileName();
        if (!writeFile(path))
            return;
        const std::weak_ptr<NotecardWindow*> self = mSelf;
        mLiveFile = std::make_unique<LLLiveLSLFile>(path, [self](const std::string& file) -> bool
        {
            const std::shared_ptr<NotecardWindow*> alive = self.lock();
            if (!alive)
                return false;
            llifstream in(file.c_str(), std::ios::binary);
            if (!in.is_open())
                return false;
            std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            (*alive)->externalChanged(text);
            return true;
        });
        mLiveFile->ignoreNextUpdate();
        mLiveFile->addToEventTimer();
        LLExternalEditor ed;
        LLExternalEditor::EErrorCode status = ed.setCommand("LL_SCRIPT_EDITOR");
        if (status != LLExternalEditor::EC_SUCCESS)
        {
            const std::string msg = status == LLExternalEditor::EC_NOT_SPECIFIED ? LLTrans::getString("ExternalEditorNotSet")
                                                                                 : LLExternalEditor::getErrorMessage(status);
            LLNotificationsUtil::add("GenericAlert", LLSD().with("MESSAGE", msg));
            return;
        }
        status = ed.run(path);
        if (status != LLExternalEditor::EC_SUCCESS)
            LLNotificationsUtil::add("GenericAlert", LLSD().with("MESSAGE", LLExternalEditor::getErrorMessage(status)));
    }
    // The external editor saved (LLPreviewNotecard::onExternalChange): its text in, as one undoable edit, then saved.
    void externalChanged(std::string text)
    {
        if (mEd.readOnly() || mV.reading)
            return;
        LLStringUtil::replaceTabsWithSpaces(text, ssedit::kTab); // (LLPreviewNotecard::loadNotecardText)
        ssedit::Buffer& b = mEd.buffer();
        b.replace(ssedit::Range{ ssedit::Pos{}, b.endPos() }, ssedit::fromUtf8(text));
        mEd.goTo(ssedit::Pos{});
        onEdited();
        saveNow();
    }

    // ---- the description (LLPreview::onCommit) ----
    bool descFocused() const
    {
        Rml::Context* c = doc ? doc->GetContext() : nullptr;
        Rml::Element* f = c ? c->GetFocusElement() : nullptr;
        return f && f->GetId() == "ncdesc";
    }
    void commitDescription()
    {
        const LLViewerInventoryItem* i = item();
        if (!i || !mV.descEdit)
            return;
        const std::string text = sspreview::cleanDescription(mV.desc);
        if (text == i->getDescription() || !i->isFinished())
            return;
        LLPointer<LLViewerInventoryItem> next = new LLViewerInventoryItem(i);
        next->setDescription(text);
        if (mObject.notNull())
        {
            if (LLViewerObject* o = gObjectList.findObject(mObject))
                o->updateInventory(next, TASK_INVENTORY_ITEM_KEY, false);
        }
        else if (i->getPermissions().getOwner() == gAgent.getID())
        {
            if (!inventory_operation_admitted(next->updateServer(false)))
                return;
            gInventory.updateItem(next);
            gInventory.notifyObservers();
        }
    }

    // ---- links (the classic editor's parse_urls: LLUrlRegistry) ----
    struct Links
    {
        std::vector<sscodepaint::LinkRun> cols; // [start, end) on the line, and its label when not its text
        std::vector<std::string>          urls, tips;
    };
    const Links& linksOf(const std::u32string& l)
    {
        if (const auto it = mLinks.find(l); it != mLinks.end())
            return it->second;
        if (mLinks.size() > 4096)
            mLinks.clear();
        Links k;
        const std::string t = ssedit::toUtf8(l);
        std::vector<size_t> lead(t.size() + 1, 0); // the letters before each byte
        for (size_t i = 0; i < t.size(); ++i)
            lead[i + 1] = lead[i] + ((static_cast<unsigned char>(t[i]) & 0xC0) != 0x80 ? 1 : 0);
        const bool trusted = mItems && mItems->isContentTrusted();
        size_t     base    = 0;
        LLUrlMatch m;
        // a label that comes later (a resident's or a group's name): the links found again, the rows again
        const std::weak_ptr<NotecardWindow*> self = mSelf;
        auto later = [self](const std::string&, const std::string&, const std::string&)
        {
            if (const std::shared_ptr<NotecardWindow*> alive = self.lock())
            {
                (*alive)->mLinks.clear();
                (*alive)->mEd.refreshLinks();
            }
        };
        while (base < t.size() && LLUrlRegistry::instance().findUrl(t.substr(base), m, later, trusted))
        {
            const size_t a = base + m.getStart(), e = base + m.getEnd() + 1;
            if (e <= a || e > t.size())
                break;
            sscodepaint::LinkRun run;
            run.a = lead[a];
            run.e = lead[e];
            if (m.getLabel() != t.substr(a, e - a)) // (a web address shows itself)
                run.label = m.getLabel();
            k.cols.push_back(std::move(run));
            k.urls.push_back(m.getUrl());
            k.tips.push_back(m.getTooltip());
            base = e;
        }
        return mLinks.emplace(l, std::move(k)).first->second;
    }
    // the link at `p` (on its letters, or just after its last), -1 when none
    int linkAt(ssedit::Pos p, const Links*& k)
    {
        if (p.line >= mEd.buffer().lineCount())
            return -1;
        k = &linksOf(mEd.buffer().lines()[p.line]);
        for (size_t i = 0; i < k->cols.size(); ++i)
            if (p.col >= k->cols[i].a && p.col <= k->cols[i].e)
                return int(i);
        return -1;
    }
    void openLink(ssedit::Pos p)
    {
        const Links* k = nullptr;
        const int    i = linkAt(p, k);
        if (i >= 0)
            LLUrlAction::clickAction(k->urls[size_t(i)], mItems && mItems->isContentTrusted());
    }
    // A link's tooltip (the classic one: what it opens) when the pointer is on one.
    std::string toolTip(Rml::Element* hover) override
    {
        if (!hover || !hover->IsClassSet("c-link"))
            return std::string();
        ssedit::Pos p;
        const Links* k = nullptr;
        const int i = mEd.pointerPos(*this, p) ? linkAt(p, k) : -1;
        return i >= 0 ? (k->tips[size_t(i)].empty() ? k->urls[size_t(i)] : k->tips[size_t(i)]) : std::string();
    }

    // ---- the embedded items ----
    std::string itemLabel(char32_t c) const
    {
        LLPointer<LLInventoryItem> i = mItems ? mItems->getEmbeddedItemFor(llwchar(c)) : nullptr;
        return i ? i->getName() : std::string("?");
    }
    std::string itemStyle(char32_t c) const
    {
        LLPointer<LLInventoryItem> i = mItems ? mItems->getEmbeddedItemFor(llwchar(c)) : nullptr;
        if (!i)
            return std::string();
        return "decorator: llimage(" + LLInventoryIcon::getIconName(i->getType(), i->getInventoryType(), i->getFlags(), false) + " solid);";
    }
    void openItem(char32_t c)
    {
        if (!mItems)
            return;
        // (an item put in since the last save must be saved first, as classic asks: ConfirmNotecardSave)
        if (!mItems->openEmbeddedItemFor(llwchar(c)) && mItems->getEmbeddedItemFor(llwchar(c)) && hasChanged())
            setStatus(word("NewUINotecardSaveToOpen"), true);
    }

    // ---- Keep a copy (an object's notecard that may not change): copied to your Notecards folder ----
    void keepCopy()
    {
        LLViewerObject* o = gObjectList.findObject(mObject);
        if (!o || !item())
            return;
        o->moveInventory(gInventory.findCategoryUUIDForType(LLFolderType::FT_NOTECARD), mItem);
        setStatus(word("NewUINotecardCopied"), false);
    }

    // ---- Delete (LLPreviewNotecard::deleteNotecard) ----
    void askDelete()
    {
        const std::weak_ptr<NotecardWindow*> self = mSelf;
        LLNotificationsUtil::add("DeleteNotecard", LLSD(), LLSD(), [self](const LLSD& n, const LLSD& r)
        {
            if (LLNotificationsUtil::getSelectedOption(n, r) != 0)
                return false;
            if (const std::shared_ptr<NotecardWindow*> alive = self.lock())
                (*alive)->deleteNow();
            return false;
        });
    }
    void deleteNow()
    {
        if (mObject.isNull())
        {
            if (LLViewerInventoryItem* i = gInventory.getItem(mItem))
                gInventory.changeItemParent(i, gInventory.findCategoryUUIDForType(LLFolderType::FT_TRASH), false);
        }
        else if (LLViewerObject* o = gObjectList.findObject(mObject))
        {
            if (dynamic_cast<LLViewerInventoryItem*>(o->getInventoryObject(mItem)))
                o->removeInventory(mItem);
        }
        mForceClose = true;
        SSNewUIWindows::instance().close(this);
    }

    // ---- find ----
    void openFind()
    {
        if (mV.loading || !mV.note.empty())
            return;
        mFind.open();
        doOnIdleOneTime([self = std::weak_ptr<NotecardWindow*>(mSelf)]()
        {
            if (const std::shared_ptr<NotecardWindow*> alive = self.lock())
                if (Rml::Element* f = (*alive)->doc ? (*alive)->doc->GetElementById("scfind") : nullptr)
                    f->Focus();
        });
    }

    void contextMenu(float x, float y)
    {
        std::vector<ssparts::MenuRow> rows = mEd.contextRows();
        ssparts::MenuRow find;
        find.label = word("NewUIScriptFindRow");
        find.keys  = "Ctrl+F";
        find.sep   = true;
        find.run   = [this]() { openFind(); };
        rows.push_back(std::move(find));
        showMenu(std::move(rows), x, y);
    }

    LLUUID                                mItem, mObject, mCreator;
    ssnotecardv::View                     mV;
    SSCodeEditor                          mEd;
    sscodefind::Find<ssnotecardv::View>   mFind{ *this, mEd, mV };
    ssparts::Events                       mEvents;
    std::shared_ptr<NotecardWindow*>      mSelf;
    LLViewerTextEditor*                   mItems = nullptr; // the unseen classic editor: the embedded items
    std::unordered_map<std::u32string, Links> mLinks;       // each line's links, by its text
    std::unique_ptr<LLLiveLSLFile>        mLiveFile;        // the external editor's file, watched
    bool                                  mStarted = false, mClosed = false, mWaitingForObject = false;
    bool                                  mHasData = false, mModifiable = false, mSaving = false, mCloseAfterSave = false;
    bool                                  mReloadKeepsEditing = false;
    ssedit::Pos                           mReloadCursor;
    int                                   mPending = 0;
    F64                                   mNextRefresh = 0.0;
};

NotecardWindow* findNotecard(const LLUUID& item, const LLUUID& object)
{
    for (SSNewUIWindow* w : SSNewUIWindows::instance().windows())
        if (NotecardWindow* n = NotecardWindow::of(w); n && n->itemId() == item && (object.isNull() || n->objectId() == object))
            return n;
    return nullptr;
}

// The request's notecard: preview_notecard's key is its item (yours), or the taskid and itemid (an object's).
void keyOf(const LLSD& key, LLUUID& item, LLUUID& object)
{
    object.setNull();
    if (key.has("itemid"))
    {
        item   = key["itemid"].asUUID();
        object = key["taskid"].asUUID();
    }
    else
        item = key.asUUID();
}

void showNotecardNow(const LLSD& key, bool toggle)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    LLUUID item, object;
    keyOf(key, item, object);
    if (!windows.active() || item.isNull() || !LLFloaterReg::canShowInstance("preview_notecard", key))
        return;
    NotecardWindow* open = findNotecard(item, object);
    if (toggle && open && windows.activeWindow() == open && !open->mMinimised)
    {
        if (open->closeRequested())
            windows.close(open);
        return;
    }
    SSNewUI::instance().releaseClassicKeyboard(); // (opened from a Build window's Contents: the list let it go)
    if (open)
        windows.open(open->kind, open->arg, false);
    else
        windows.open(kKind, argFor(item, object), true);
}
} // namespace

bool ssNewUIShowNotecard(const LLSD& key, bool toggle)
{
    if (!ssroute::opensNative(kKind, SSNewUIWindows::instance().routeState()))
        return false;
    LLUUID item, object;
    keyOf(key, item, object);
    if (item.isNull() || !LLFloaterReg::canShowInstance("preview_notecard", key))
        return true; // refused as the classic preview would be: nothing opens
    doOnIdleOneTime([key, toggle]() { showNotecardNow(key, toggle); });
    return true;
}

bool ssNewUIIsNotecard(const SSNewUIWindow* w) { return w && w->kind == kKind; }

void ssNewUIHideNotecard(const LLUUID& item, bool noSaving)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (item.isNull() || !windows.active())
        return;
    if (NotecardWindow* n = findNotecard(item, LLUUID::null))
    {
        n->mForceClose = noSaving;
        if (noSaving || n->closeRequested())
            windows.close(n);
    }
}

void ssNewUIOpenClassicNotecard(SSNewUIWindow* w)
{
    NotecardWindow* n = NotecardWindow::of(w);
    if (!n || !n->closeRequested()) // (unsaved changes ask first)
        return;
    const LLUUID item = n->itemId(), object = n->objectId();
    SSNewUIWindows::instance().close(n);
    SSNewUIClassicProfile classic; // (the routing table's bypass: the classic floater itself opens)
    if (object.isNull())
    {
        LLFloaterReg::showInstance("preview_notecard", LLSD(item), TAKE_FOCUS_YES);
        return;
    }
    LLSD key;
    key["taskid"] = object;
    key["itemid"] = item;
    if (LLPreviewNotecard* p = LLFloaterReg::showTypedInstance<LLPreviewNotecard>("preview_notecard", key, TAKE_FOCUS_YES))
        p->setObjectID(object);
}

void ssNewUIRegisterNotecard(SSNewUIWindows& windows)
{
    SSNewUIWindows::Kind k;
    k.kind    = kKind;
    k.title   = "Notecard";
    k.place   = { 120.f, 96.f, 520.f, 440.f };
    k.minW    = 320.f;
    k.minH    = 200.f;
    k.multi   = true;  // one per notecard
    k.restore = false; // not reopened at login (as the classic previews)
    k.make    = [](const std::string& arg) -> std::unique_ptr<SSNewUIWindow>
    {
        LLUUID item, object;
        parseArg(arg, item, object);
        return std::make_unique<NotecardWindow>(item, object);
    };
    windows.registerKind(k);
}
