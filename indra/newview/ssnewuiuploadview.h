// #703 The Upload window's data model (decision 27, boards 30 to 30e; data model "upload", SSNewUIUploadDocs::kUploadRml):
// what the document binds, and the one event it sends (upev). RmlUi only, no viewer code: the controller
// (ssnewuiupload.cpp) fills it from the files it read, the lab (rmluilab_newui.cpp) from the boards' samples, through the
// same bind(). Every word shown comes from strings.xml (NewUIUpload*; the defaults here are the English, for the lab).
// The frame's variables (title, status, the menu) are the framework's.
#pragma once

#include "ssnewuipartsbind.h"

#include <RmlUi/Core/DataModelHandle.h>

#include <string>
#include <vector>

namespace ssuploadv
{
// The document's own words (the rows' and the panes' texts are the controller's, made from strings.xml).
struct Words
{
    std::string addFiles = "Add files\xE2\x80\xA6", clear = "Clear", cancel = "Cancel", pickOne = "Select a file to see its settings.",
                // the empty window: its drop area (board 30d)
                dropHere = "Drop files here",
                empty    = "Pictures, sounds, animations, models, materials, notecards and scripts, any number",
                name = "Name", transparency = "Transparency", size = "Size", fullSize = "Full size", lossless = "Lossless",
                length = "Length", parts = "Uploads as", music = "Music notecard",
                openAnimation = "Open in the animation uploader",
                animationNote = "Priority, loop and hand pose are set there. Here it uploads with the file's own.",
                problems = "Checked here", stillUploads = "It uploads, but will not run until it is fixed.", lines = "Lines",
                materials = "Materials", materialKind = "Material", modelMats = "Materials", modelMatsNote = "They upload with the model, into its folder.", materialsNote = "The rest is edited after upload, in the material window.",
                openModel = "Open in the model window", modelLandImpact = "Land impact", modelFee = "Upload fee",
                modelDetail = "Detail", collidesAs = "Collides as", modelSize = "Size", modelSettings = "Settings",
                uploadAs = "Upload as",
                // where the files go, and uploading (boards 30d, 30e)
                into = "Into", retry = "Retry", remove = "Remove", inWord = "In", showInInventory = "Show in Inventory", copyKey = "Copy its key",
                putOnSelected = "Apply materials", reload = "Reload", matLeaveOut = "Leave this material out", matPutBack = "Upload this material too", play = "Play", stop = "Stop",
                previewHint = "Drag to turn \xC2\xB7 Wheel to zoom", frameAgain = "Frame it again",
                afterUpload = "It uploads with the next Upload, once this one has ended.";
};

// A file's row: its icon (a decorator), its name, what it becomes (a menu when it can be more than one thing), its size,
// length or items, and its fee. Once sent (board 30e, `up`) the row is its progress: its state (`st`, `stc` "ok", "bad"
// or ""), a bar for a row of several items (`prog`, `pct` of its items ended), the link to where it went, Retry.
// One material of a glTF file: its name, its textures, its fee.
struct MatV
{
    std::string name, textures, fee;
    std::string shared; // its textures another material brings: which, on hover ("3 textures, shared")
    bool        on = true, fixed = false; // ticked (it uploads); fixed: its tick can't change (sent, or the file's last one)
    bool operator==(const MatV& o) const
    {
        return name == o.name && textures == o.textures && fee == o.fee && shared == o.shared && on == o.on && fixed == o.fixed;
    }
};
struct RowV
{
    std::string name, kind, fact, fee, icon = "none";
    bool        menu = false, sel = false, bad = false, dim = false; // dim: not read yet
    std::string st, stc, link;
    bool        up = false, prog = false, retry = false;
    int         pct = 0;
    std::string head; // over this row: "Not uploaded (2)", the rows that did not upload grouped below the others
    bool        fade = false; // uploaded a while ago: it fades from the list
    bool        reload = false, spin = false, wait = false; // its reload button; turning while read; waiting its turn
    std::vector<MatV> kids;   // a .glb's materials under its row (their textures and fees)
    bool operator==(const RowV& o) const
    {
        return name == o.name && kind == o.kind && fact == o.fact && fee == o.fee && icon == o.icon && menu == o.menu &&
               sel == o.sel && bad == o.bad && dim == o.dim && st == o.st && stc == o.stc && link == o.link && up == o.up &&
               prog == o.prog && retry == o.retry && pct == o.pct && head == o.head && fade == o.fade && kids == o.kids &&
               reload == o.reload && spin == o.spin && wait == o.wait;
    }
};
// A choice of a segmented control (Upload as, for several rows).
struct SegV
{
    std::string label;
    bool        on = false;
    bool operator==(const SegV& o) const { return label == o.label && on == o.on; }
};

struct View
{
    Words             w;
    std::vector<RowV> rows;
    std::string       listNote; // under the list: a file that cannot upload, and what to do
    // the pane: the selected row's kind ("picture", "sound", "animation", "script", "notecard", "material", "model"),
    // "error" (it cannot upload), "many" (several rows selected) or "" (none)
    std::string pane, paneTitle, paneNote, fName;
    bool        nameOn = false;
    // a picture
    std::string alpha, alphaNote, sizeLimit, sizeFull, fullNote, losslessNote;
    bool        sizeChoice = false, full = false, losslessOn = false, lossless = false;
    // a sound; an animation's length
    std::string length, partsText, partsNote, musicNote;
    bool        musicOn = false, music = false, animOpen = false; // animOpen: a .bvh (its uploader sets the rest)
    // a script
    std::string problemCount, problem;
    bool        problemBad = false;
    // a notecard
    std::string lines;
    // a material file
    std::vector<MatV> mats;
    // a model (board 31d): its land impact and fee once worked out, Detail, Collides as, Size, whose settings it has,
    // and what stops it
    std::string modelLi, modelFee, modelDetail, modelPhysics, modelSize, modelSettings, modelProblem;
    // several rows
    std::string       manyHead;
    std::vector<SegV> kinds;
    // a sent row (board 30e): how it went (`sentState` "ok", "bad" or ""), its name, where it went (a link), Show in
    // Inventory and Copy its key once it is an item, Retry when it failed and was not charged
    std::string sentHead, sentState, sentName, sentIn;
    bool        sentShow = false, sentKey = false, sentRetry = false, sentPutOn = false;
    bool        matsOpen = true;                  // the model's Materials unfolded
    std::string modelPhysicsFull, modelDetailFull; // (the rows' full text, on hover)
    std::string busyNote;                         // what is still being read, while it is
    bool        prevOn = false;                   // the selected picture's preview (decorator `prev`, prevW x prevH dp)
    std::string prev;
    int         prevW = 0, prevH = 0;
    bool        sndPlaying = false;               // the selected sound plays (or is being decoded to)
    std::string sndTime, sndNote;                 // where it is / how long; why it cannot play
    std::string prevNote;                         // a model's preview still on its way
    // the empty window's drop area (board 30d), lit while files from outside the viewer are dragged over the window
    bool dropOn = false;
    // Into (board 30d): Each kind's folder, or a folder; greyed while it uploads
    std::string intoName = "Each kind's folder";
    bool        intoOn = true;
    // the footer: while it uploads (`busy`), the progress and Stop; when it ends, the end line, Retry for the failures
    // and Upload for what is still listed
    std::string count, upload = "Upload", stop = "Stop", retryAll;
    bool        uploadOn = false, busy = false, stopShown = false, stopOn = false;
};

// The document's one event: upev('name', ...) with the mouse event.
inline bool bind(Rml::DataModelConstructor& m, View& v, const ssparts::Dispatch& dispatch)
{
    if (auto r = m.RegisterStruct<MatV>())
    {
        r.RegisterMember("name", &MatV::name);
        r.RegisterMember("textures", &MatV::textures);
        r.RegisterMember("fee", &MatV::fee);
        r.RegisterMember("shared", &MatV::shared);
        r.RegisterMember("on", &MatV::on);
        r.RegisterMember("fixed", &MatV::fixed);
    }
    m.RegisterArray<std::vector<MatV>>();
    if (auto r = m.RegisterStruct<RowV>())
    {
        r.RegisterMember("name", &RowV::name);
        r.RegisterMember("kind", &RowV::kind);
        r.RegisterMember("fact", &RowV::fact);
        r.RegisterMember("fee", &RowV::fee);
        r.RegisterMember("icon", &RowV::icon);
        r.RegisterMember("menu", &RowV::menu);
        r.RegisterMember("sel", &RowV::sel);
        r.RegisterMember("bad", &RowV::bad);
        r.RegisterMember("dim", &RowV::dim);
        r.RegisterMember("st", &RowV::st);
        r.RegisterMember("stc", &RowV::stc);
        r.RegisterMember("link", &RowV::link);
        r.RegisterMember("up", &RowV::up);
        r.RegisterMember("prog", &RowV::prog);
        r.RegisterMember("retry", &RowV::retry);
        r.RegisterMember("pct", &RowV::pct);
        r.RegisterMember("head", &RowV::head);
        r.RegisterMember("fade", &RowV::fade);
        r.RegisterMember("reload", &RowV::reload);
        r.RegisterMember("spin", &RowV::spin);
        r.RegisterMember("wait", &RowV::wait);
        r.RegisterMember("kids", &RowV::kids);
    }
    if (auto r = m.RegisterStruct<SegV>())
    {
        r.RegisterMember("label", &SegV::label);
        r.RegisterMember("on", &SegV::on);
    }
    m.RegisterArray<std::vector<RowV>>();
    m.RegisterArray<std::vector<SegV>>();
    bool ok = true;
    ok &= bool(m.Bind("wAddFiles", &v.w.addFiles));
    ok &= bool(m.Bind("wClear", &v.w.clear));
    ok &= bool(m.Bind("wCancel", &v.w.cancel));
    ok &= bool(m.Bind("wPickOne", &v.w.pickOne));
    ok &= bool(m.Bind("wDropHere", &v.w.dropHere));
    ok &= bool(m.Bind("wEmpty", &v.w.empty));
    ok &= bool(m.Bind("wName", &v.w.name));
    ok &= bool(m.Bind("wTransparency", &v.w.transparency));
    ok &= bool(m.Bind("wSize", &v.w.size));
    ok &= bool(m.Bind("wFullSize", &v.w.fullSize));
    ok &= bool(m.Bind("wLossless", &v.w.lossless));
    ok &= bool(m.Bind("wLength", &v.w.length));
    ok &= bool(m.Bind("wParts", &v.w.parts));
    ok &= bool(m.Bind("wMusic", &v.w.music));
    ok &= bool(m.Bind("wOpenAnimation", &v.w.openAnimation));
    ok &= bool(m.Bind("wAnimationNote", &v.w.animationNote));
    ok &= bool(m.Bind("wProblems", &v.w.problems));
    ok &= bool(m.Bind("wStillUploads", &v.w.stillUploads));
    ok &= bool(m.Bind("wLines", &v.w.lines));
    ok &= bool(m.Bind("wMaterials", &v.w.materials));
    ok &= bool(m.Bind("wMaterialsNote", &v.w.materialsNote));
    ok &= bool(m.Bind("wMaterialKind", &v.w.materialKind));
    ok &= bool(m.Bind("wModelMats", &v.w.modelMats));
    ok &= bool(m.Bind("wModelMatsNote", &v.w.modelMatsNote));
    ok &= bool(m.Bind("wOpenModel", &v.w.openModel));
    ok &= bool(m.Bind("wModelLandImpact", &v.w.modelLandImpact));
    ok &= bool(m.Bind("wModelFee", &v.w.modelFee));
    ok &= bool(m.Bind("wModelDetail", &v.w.modelDetail));
    ok &= bool(m.Bind("wCollidesAs", &v.w.collidesAs));
    ok &= bool(m.Bind("wModelSize", &v.w.modelSize));
    ok &= bool(m.Bind("wModelSettings", &v.w.modelSettings));
    ok &= bool(m.Bind("modelLi", &v.modelLi));
    ok &= bool(m.Bind("modelFee", &v.modelFee));
    ok &= bool(m.Bind("modelDetail", &v.modelDetail));
    ok &= bool(m.Bind("modelPhysics", &v.modelPhysics));
    ok &= bool(m.Bind("modelSize", &v.modelSize));
    ok &= bool(m.Bind("modelSettings", &v.modelSettings));
    ok &= bool(m.Bind("modelProblem", &v.modelProblem));
    ok &= bool(m.Bind("wUploadAs", &v.w.uploadAs));
    ok &= bool(m.Bind("wInto", &v.w.into));
    ok &= bool(m.Bind("wRetry", &v.w.retry));
    ok &= bool(m.Bind("wRemove", &v.w.remove));
    ok &= bool(m.Bind("wIn", &v.w.inWord));
    ok &= bool(m.Bind("wShowInInventory", &v.w.showInInventory));
    ok &= bool(m.Bind("wCopyKey", &v.w.copyKey));
    ok &= bool(m.Bind("wPutOnSelected", &v.w.putOnSelected));
    ok &= bool(m.Bind("wAfterUpload", &v.w.afterUpload));
    ok &= bool(m.Bind("rows", &v.rows));
    ok &= bool(m.Bind("listNote", &v.listNote));
    ok &= bool(m.Bind("pane", &v.pane));
    ok &= bool(m.Bind("paneTitle", &v.paneTitle));
    ok &= bool(m.Bind("paneNote", &v.paneNote));
    ok &= bool(m.Bind("fName", &v.fName));
    ok &= bool(m.Bind("nameOn", &v.nameOn));
    ok &= bool(m.Bind("alpha", &v.alpha));
    ok &= bool(m.Bind("alphaNote", &v.alphaNote));
    ok &= bool(m.Bind("sizeLimit", &v.sizeLimit));
    ok &= bool(m.Bind("sizeFull", &v.sizeFull));
    ok &= bool(m.Bind("fullNote", &v.fullNote));
    ok &= bool(m.Bind("losslessNote", &v.losslessNote));
    ok &= bool(m.Bind("sizeChoice", &v.sizeChoice));
    ok &= bool(m.Bind("full", &v.full));
    ok &= bool(m.Bind("losslessOn", &v.losslessOn));
    ok &= bool(m.Bind("lossless", &v.lossless));
    ok &= bool(m.Bind("length", &v.length));
    ok &= bool(m.Bind("partsText", &v.partsText));
    ok &= bool(m.Bind("partsNote", &v.partsNote));
    ok &= bool(m.Bind("musicNote", &v.musicNote));
    ok &= bool(m.Bind("musicOn", &v.musicOn));
    ok &= bool(m.Bind("music", &v.music));
    ok &= bool(m.Bind("animOpen", &v.animOpen));
    ok &= bool(m.Bind("problemCount", &v.problemCount));
    ok &= bool(m.Bind("problem", &v.problem));
    ok &= bool(m.Bind("problemBad", &v.problemBad));
    ok &= bool(m.Bind("lines", &v.lines));
    ok &= bool(m.Bind("mats", &v.mats));
    ok &= bool(m.Bind("manyHead", &v.manyHead));
    ok &= bool(m.Bind("kinds", &v.kinds));
    ok &= bool(m.Bind("count", &v.count));
    ok &= bool(m.Bind("upload", &v.upload));
    ok &= bool(m.Bind("uploadOn", &v.uploadOn));
    ok &= bool(m.Bind("sentHead", &v.sentHead));
    ok &= bool(m.Bind("sentState", &v.sentState));
    ok &= bool(m.Bind("sentName", &v.sentName));
    ok &= bool(m.Bind("sentIn", &v.sentIn));
    ok &= bool(m.Bind("sentShow", &v.sentShow));
    ok &= bool(m.Bind("sentPutOn", &v.sentPutOn));
    ok &= bool(m.Bind("matsOpen", &v.matsOpen));
    ok &= bool(m.Bind("busyNote", &v.busyNote));
    ok &= bool(m.Bind("wPreviewHint", &v.w.previewHint));
    ok &= bool(m.Bind("wFrameAgain", &v.w.frameAgain));
    ok &= bool(m.Bind("prevOn", &v.prevOn));
    ok &= bool(m.Bind("prev", &v.prev));
    ok &= bool(m.Bind("prevW", &v.prevW));
    ok &= bool(m.Bind("prevH", &v.prevH));
    ok &= bool(m.Bind("prevNote", &v.prevNote));
    ok &= bool(m.Bind("sndPlaying", &v.sndPlaying));
    ok &= bool(m.Bind("sndTime", &v.sndTime));
    ok &= bool(m.Bind("sndNote", &v.sndNote));
    ok &= bool(m.Bind("wPlay", &v.w.play));
    ok &= bool(m.Bind("wStopSound", &v.w.stop));
    ok &= bool(m.Bind("wReload", &v.w.reload));
    ok &= bool(m.Bind("wMatLeaveOut", &v.w.matLeaveOut));
    ok &= bool(m.Bind("wMatPutBack", &v.w.matPutBack));
    ok &= bool(m.Bind("sentKey", &v.sentKey));
    ok &= bool(m.Bind("sentRetry", &v.sentRetry));
    ok &= bool(m.Bind("intoName", &v.intoName));
    ok &= bool(m.Bind("intoOn", &v.intoOn));
    ok &= bool(m.Bind("dropOn", &v.dropOn));
    ok &= bool(m.Bind("stop", &v.stop));
    ok &= bool(m.Bind("retryAll", &v.retryAll));
    ok &= bool(m.Bind("busy", &v.busy));
    ok &= bool(m.Bind("stopShown", &v.stopShown));
    ok &= bool(m.Bind("stopOn", &v.stopOn));
    ok &= ssparts::bindEvent(m, "upev", dispatch);
    return ok;
}
} // namespace ssuploadv
