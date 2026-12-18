// #703 The model window's data model (decision 27, boards 31 to 31e; data model "model", SSNewUIModelDocs::kModelRml):
// what the document binds, and the one event it sends (mev). RmlUi only, no viewer code: the controller
// (ssnewuimodel.cpp) fills it from the model engine (ssnewuimodelengine.h), the lab (rmluilab_newui.cpp) from board 31's
// numbers, through the same bind(). Every word shown comes from strings.xml (NewUIModel*; the defaults here are the
// English, for the lab). The frame's variables (title, status, the menu) are the framework's.
#pragma once

#include "ssnewuipartsbind.h"

#include <RmlUi/Core/DataModelHandle.h>

#include <string>
#include <vector>

namespace ssmodelv
{
// The document's own words (the sections' texts are the controller's, made from strings.xml).
struct Words
{
    std::string landImpact = "Land impact", uploadFee = "Upload fee", detail = "Detail", rigging = "Rigging",
                physics = "Physics", size = "Size and textures", loadAgain = "Load again", tryAgain = "Try again",
                uploadAgain = "Upload again", chooseFile = "Choose a file…", reloadFiles = "Reload files", cancel = "Cancel",
                reloadTip = "Read the model's files again, after a change to them. Your settings stay.",
                setsIt = "Sets it", high = "High", medium = "Medium", low = "Low", lowest = "Lowest";
    // Physics (board 31c)
    std::string collidesAs = "Collides as", advanced = "Advanced", shapeFrom = "Shape from", fit = "Fit",
                looser = "Looser", closer = "Closer", hullsAtMost = "Hulls at most", closeHoles = "Close holes",
                simplify = "Simplify", less = "Less", more = "More",
                analyseAgain = "Analyze again after a change here.";
    // Name and Root link; Rigging; Size and textures (boards 31b, 31e)
    std::string name = "Name", rootLink = "Root link", skinWeights = "Skin weights", jointPositions = "Joint positions",
                lockScale = "Lock scale", scale = "Scale", includeTextures = "Include textures";
    // Materials (board 31e, stage 3): the section, its switch, the columns, Put them on and Into
    std::string materials = "Materials", matsSwitch = "Upload them with the model", matFace = "Face", matTextures = "Textures",
                matFee = "Fee", putThemOn = "Put them on", into = "Into";
    // each Advanced row's classic name, shown on pointing (ssmodel::classicNameKey)
    std::string tShape, tFit, tHulls, tHoles, tSimplify;
};

// A view toggle over the preview (Textures, Edges, Physics; Skin weights and Joints for a rigged model).
struct ToggleV
{
    std::string label;
    bool        on = false;
    bool operator==(const ToggleV& o) const { return label == o.label && on == o.on; }
};
// One part of the land impact (Download, Physics, Server); the largest sets it.
struct PartV
{
    std::string label, value;
    bool        sets = false;
    bool operator==(const PartV& o) const { return label == o.label && value == o.value && sets == o.sets; }
};
// A link's distance track (board 31): its name, picked out or not, the widths of its High, Medium and Low spans on the
// track's scale (Lowest takes the rest), and the level it shows at the distance (3 High .. 0 Lowest).
struct TrackV
{
    std::string name, w3, w2, w1;
    bool        picked = false;
    int         cur = 3;
    bool operator==(const TrackV& o) const
    {
        return name == o.name && w3 == o.w3 && w2 == o.w2 && w1 == o.w1 && picked == o.picked && cur == o.cur;
    }
};
// A distance under the tracks ("10 m"), where it sits; the last one is at the end.
struct TickV
{
    std::string label, left;
    bool        end = false;
    bool operator==(const TickV& o) const { return label == o.label && left == o.left && end == o.end; }
};
// A level of detail in Detail (High .. Lowest): where it comes from (a menu below High), its triangles (a field when
// generated), its share of High, and how a file of its own was found.
struct LevelV
{
    std::string name, src, tris, share, found;
    bool        menu = false, gen = false;
    bool operator==(const LevelV& o) const
    {
        return name == o.name && src == o.src && tris == o.tris && share == o.share && found == o.found &&
               menu == o.menu && gen == o.gen;
    }
};
// A material of the file (board 31e): its name, the faces it is on ("0, 2", or "Chair 1, Cushion 0" with several links),
// its textures ("colour, normal", or "Wood's normal" for one it shares) and its fee ("L$20" or "free").
struct MatRowV
{
    std::string name, face, tex, fee;
    bool operator==(const MatRowV& o) const { return name == o.name && face == o.face && tex == o.tex && fee == o.fee; }
};
// A problem on its section ("file", "detail", "rigging", "physics", "upload"): what happened, and when it stops the
// upload (bad), what to change in the file, with Load again.
struct ProbV
{
    std::string sec, text, fix;
    bool        bad = false;
    bool operator==(const ProbV& o) const { return sec == o.sec && text == o.text && fix == o.fix && bad == o.bad; }
};

struct View
{
    Words w;
    // the preview: the engine's texture (an llpicture decorator), or a note while there is none
    std::string pic, picNote;
    bool        picOn = false;
    std::vector<ToggleV> toggles;
    // the distance: a track per link, the ticks, the handle (where the distance sits, "62.8%"), the line over the
    // preview ("At 8 m: chair Medium, cushion Low"; "" at 0 m)
    std::vector<TrackV> tracks;
    std::vector<TickV>  ticks;
    std::string         handle = "0%", atLine;
    // Detail: the four levels, and the note on the link that reaches Lowest nearest
    std::vector<LevelV> levels;
    std::string         lowestNote;
    // Physics: Collides as, Analyse (only for Convex hulls; Stop while it runs) and its result, a note (while worn),
    // and Advanced (folded): Shape from, Fit and Simplify ("40%" along their steps), Hulls at most, Close holes
    std::string collides, analyse = "Analyze", hullsNote, physicsNote;
    bool        analyseOn = false, advOpen = false;
    std::string shapeFromV, fitAt = "20%", hullsMax = "8", simplifyAt = "60%";
    bool        closeHoles = true;
    // Name (a field; "from the file name" while it is) and Root link (read-only, with several links)
    std::string name, nameNote, root, rootNote;
    bool        nameOn = false, rootOn = false;
    // Materials (a .glb that comes with materials): the section, the switch (they come with the model), a row each,
    // the caption, Put them on, and what a failure part way charged with Retry for the rest. Into reads where it goes.
    bool        matsOn = false, matsSwitch = true, intoOn = false, matRetryOn = false;
    std::vector<MatRowV> matRows;
    std::string matsSum, matsNote, matCaption, putOn, intoV, matFail, matRetry;
    std::vector<PartV> feeParts;   // under the land impact: Model L$14, Materials L$20
    // Rigging: Skin weights and Joint positions with what the file has; Lock scale while Joint positions is on
    bool        skin = true, joints = false, lockScale = false;
    std::string skinNote, jointsNote;
    // Size and textures: Scale (a field) and the size it gives; Include textures when the file has some, and its cost
    std::string scaleV = "1.00", sizeNote, texturesNote;
    bool        texturesRow = false, textures = false;
    // the land impact and the fee, always shown ("" until the first quote answers)
    std::string li = "\xE2\x80\x93", liNote, fee = "\xE2\x80\x93";
    std::vector<PartV> parts;
    // the sections: the one open ("detail", "rigging", "physics", "size" or ""), each folded to its summary
    // which sections are open: each on its own (owner, 2026-12-07: opening one no longer closes the others)
    bool openDetail = true, openRigging = false, openPhysics = false, openMats = false, openSize = false;
    std::string detailSum, riggingSum, physicsSum, sizeSum;
    bool        rigged = false;
    std::vector<ProbV> probs;
    // the footer: why Upload cannot be pressed (footBad: a problem), Try again for a fee that could not be asked, and
    // Upload with the fee on it
    std::string footNote, upload = "Upload";
    bool        footBad = false, retryOn = false, uploadOn = false, reloadOn = false;
    bool        againOn = false; // the last upload may have been charged: Upload again (asks a new quote)
    // opened from a row of the Upload window with other models listed: Same settings for the other N (a toggle)
    std::string others;
    bool        othersOn = false, sameOn = false;
};

// The document's one event: mev('name', ...) with the mouse event.
inline bool bind(Rml::DataModelConstructor& m, View& v, const ssparts::Dispatch& dispatch)
{
    if (auto r = m.RegisterStruct<ToggleV>())
    {
        r.RegisterMember("label", &ToggleV::label);
        r.RegisterMember("on", &ToggleV::on);
    }
    if (auto r = m.RegisterStruct<PartV>())
    {
        r.RegisterMember("label", &PartV::label);
        r.RegisterMember("value", &PartV::value);
        r.RegisterMember("sets", &PartV::sets);
    }
    if (auto r = m.RegisterStruct<TrackV>())
    {
        r.RegisterMember("name", &TrackV::name);
        r.RegisterMember("w3", &TrackV::w3);
        r.RegisterMember("w2", &TrackV::w2);
        r.RegisterMember("w1", &TrackV::w1);
        r.RegisterMember("picked", &TrackV::picked);
        r.RegisterMember("cur", &TrackV::cur);
    }
    if (auto r = m.RegisterStruct<TickV>())
    {
        r.RegisterMember("label", &TickV::label);
        r.RegisterMember("left", &TickV::left);
        r.RegisterMember("end", &TickV::end);
    }
    if (auto r = m.RegisterStruct<LevelV>())
    {
        r.RegisterMember("name", &LevelV::name);
        r.RegisterMember("src", &LevelV::src);
        r.RegisterMember("tris", &LevelV::tris);
        r.RegisterMember("share", &LevelV::share);
        r.RegisterMember("found", &LevelV::found);
        r.RegisterMember("menu", &LevelV::menu);
        r.RegisterMember("gen", &LevelV::gen);
    }
    if (auto r = m.RegisterStruct<ProbV>())
    {
        r.RegisterMember("sec", &ProbV::sec);
        r.RegisterMember("text", &ProbV::text);
        r.RegisterMember("fix", &ProbV::fix);
        r.RegisterMember("bad", &ProbV::bad);
    }
    if (auto r = m.RegisterStruct<MatRowV>())
    {
        r.RegisterMember("name", &MatRowV::name);
        r.RegisterMember("face", &MatRowV::face);
        r.RegisterMember("tex", &MatRowV::tex);
        r.RegisterMember("fee", &MatRowV::fee);
    }
    m.RegisterArray<std::vector<MatRowV>>();
    m.RegisterArray<std::vector<ToggleV>>();
    m.RegisterArray<std::vector<PartV>>();
    m.RegisterArray<std::vector<ProbV>>();
    m.RegisterArray<std::vector<TrackV>>();
    m.RegisterArray<std::vector<TickV>>();
    m.RegisterArray<std::vector<LevelV>>();
    bool ok = true;
    ok &= bool(m.Bind("wLandImpact", &v.w.landImpact));
    ok &= bool(m.Bind("wUploadFee", &v.w.uploadFee));
    ok &= bool(m.Bind("wDetail", &v.w.detail));
    ok &= bool(m.Bind("wRigging", &v.w.rigging));
    ok &= bool(m.Bind("wPhysics", &v.w.physics));
    ok &= bool(m.Bind("wSize", &v.w.size));
    ok &= bool(m.Bind("wLoadAgain", &v.w.loadAgain));
    ok &= bool(m.Bind("wChooseFile", &v.w.chooseFile));
    ok &= bool(m.Bind("wReloadFiles", &v.w.reloadFiles));
    ok &= bool(m.Bind("wCancel", &v.w.cancel));
    ok &= bool(m.Bind("wReloadTip", &v.w.reloadTip));
    ok &= bool(m.Bind("wTryAgain", &v.w.tryAgain));
    ok &= bool(m.Bind("wUploadAgain", &v.w.uploadAgain));
    ok &= bool(m.Bind("wSetsIt", &v.w.setsIt));
    ok &= bool(m.Bind("wHigh", &v.w.high));
    ok &= bool(m.Bind("wMedium", &v.w.medium));
    ok &= bool(m.Bind("wLow", &v.w.low));
    ok &= bool(m.Bind("wLowest", &v.w.lowest));
    ok &= bool(m.Bind("wCollidesAs", &v.w.collidesAs));
    ok &= bool(m.Bind("wAdvanced", &v.w.advanced));
    ok &= bool(m.Bind("wShapeFrom", &v.w.shapeFrom));
    ok &= bool(m.Bind("wFit", &v.w.fit));
    ok &= bool(m.Bind("wLooser", &v.w.looser));
    ok &= bool(m.Bind("wCloser", &v.w.closer));
    ok &= bool(m.Bind("wHullsAtMost", &v.w.hullsAtMost));
    ok &= bool(m.Bind("wCloseHoles", &v.w.closeHoles));
    ok &= bool(m.Bind("wSimplify", &v.w.simplify));
    ok &= bool(m.Bind("wLess", &v.w.less));
    ok &= bool(m.Bind("wMore", &v.w.more));
    ok &= bool(m.Bind("wAnalyseAgain", &v.w.analyseAgain));
    ok &= bool(m.Bind("wName", &v.w.name));
    ok &= bool(m.Bind("wRootLink", &v.w.rootLink));
    ok &= bool(m.Bind("wSkinWeights", &v.w.skinWeights));
    ok &= bool(m.Bind("wJointPositions", &v.w.jointPositions));
    ok &= bool(m.Bind("wLockScale", &v.w.lockScale));
    ok &= bool(m.Bind("wScale", &v.w.scale));
    ok &= bool(m.Bind("wIncludeTextures", &v.w.includeTextures));
    ok &= bool(m.Bind("wMaterials", &v.w.materials));
    ok &= bool(m.Bind("wMatsSwitch", &v.w.matsSwitch));
    ok &= bool(m.Bind("wMatFace", &v.w.matFace));
    ok &= bool(m.Bind("wMatTextures", &v.w.matTextures));
    ok &= bool(m.Bind("wMatFee", &v.w.matFee));
    ok &= bool(m.Bind("wPutThemOn", &v.w.putThemOn));
    ok &= bool(m.Bind("wInto", &v.w.into));
    ok &= bool(m.Bind("matsOn", &v.matsOn));
    ok &= bool(m.Bind("matsSwitch", &v.matsSwitch));
    ok &= bool(m.Bind("intoOn", &v.intoOn));
    ok &= bool(m.Bind("matRetryOn", &v.matRetryOn));
    ok &= bool(m.Bind("matRows", &v.matRows));
    ok &= bool(m.Bind("matsSum", &v.matsSum));
    ok &= bool(m.Bind("matsNote", &v.matsNote));
    ok &= bool(m.Bind("matCaption", &v.matCaption));
    ok &= bool(m.Bind("putOn", &v.putOn));
    ok &= bool(m.Bind("intoV", &v.intoV));
    ok &= bool(m.Bind("matFail", &v.matFail));
    ok &= bool(m.Bind("matRetry", &v.matRetry));
    ok &= bool(m.Bind("feeParts", &v.feeParts));
    ok &= bool(m.Bind("tShape", &v.w.tShape));
    ok &= bool(m.Bind("tFit", &v.w.tFit));
    ok &= bool(m.Bind("tHulls", &v.w.tHulls));
    ok &= bool(m.Bind("tHoles", &v.w.tHoles));
    ok &= bool(m.Bind("tSimplify", &v.w.tSimplify));
    ok &= bool(m.Bind("pic", &v.pic));
    ok &= bool(m.Bind("picNote", &v.picNote));
    ok &= bool(m.Bind("picOn", &v.picOn));
    ok &= bool(m.Bind("toggles", &v.toggles));
    ok &= bool(m.Bind("tracks", &v.tracks));
    ok &= bool(m.Bind("ticks", &v.ticks));
    ok &= bool(m.Bind("handle", &v.handle));
    ok &= bool(m.Bind("atLine", &v.atLine));
    ok &= bool(m.Bind("levels", &v.levels));
    ok &= bool(m.Bind("lowestNote", &v.lowestNote));
    ok &= bool(m.Bind("collides", &v.collides));
    ok &= bool(m.Bind("analyse", &v.analyse));
    ok &= bool(m.Bind("hullsNote", &v.hullsNote));
    ok &= bool(m.Bind("physicsNote", &v.physicsNote));
    ok &= bool(m.Bind("analyseOn", &v.analyseOn));
    ok &= bool(m.Bind("advOpen", &v.advOpen));
    ok &= bool(m.Bind("shapeFrom", &v.shapeFromV));
    ok &= bool(m.Bind("fitAt", &v.fitAt));
    ok &= bool(m.Bind("hullsMax", &v.hullsMax));
    ok &= bool(m.Bind("simplifyAt", &v.simplifyAt));
    ok &= bool(m.Bind("closeHoles", &v.closeHoles));
    ok &= bool(m.Bind("name", &v.name));
    ok &= bool(m.Bind("nameNote", &v.nameNote));
    ok &= bool(m.Bind("nameOn", &v.nameOn));
    ok &= bool(m.Bind("root", &v.root));
    ok &= bool(m.Bind("rootNote", &v.rootNote));
    ok &= bool(m.Bind("rootOn", &v.rootOn));
    ok &= bool(m.Bind("skin", &v.skin));
    ok &= bool(m.Bind("joints", &v.joints));
    ok &= bool(m.Bind("lockScale", &v.lockScale));
    ok &= bool(m.Bind("skinNote", &v.skinNote));
    ok &= bool(m.Bind("jointsNote", &v.jointsNote));
    ok &= bool(m.Bind("scaleV", &v.scaleV));
    ok &= bool(m.Bind("sizeNote", &v.sizeNote));
    ok &= bool(m.Bind("texturesNote", &v.texturesNote));
    ok &= bool(m.Bind("texturesRow", &v.texturesRow));
    ok &= bool(m.Bind("textures", &v.textures));
    ok &= bool(m.Bind("li", &v.li));
    ok &= bool(m.Bind("liNote", &v.liNote));
    ok &= bool(m.Bind("fee", &v.fee));
    ok &= bool(m.Bind("parts", &v.parts));
    ok &= bool(m.Bind("openDetail", &v.openDetail));
    ok &= bool(m.Bind("openRigging", &v.openRigging));
    ok &= bool(m.Bind("openPhysics", &v.openPhysics));
    ok &= bool(m.Bind("openMats", &v.openMats));
    ok &= bool(m.Bind("openSize", &v.openSize));
    ok &= bool(m.Bind("detailSum", &v.detailSum));
    ok &= bool(m.Bind("riggingSum", &v.riggingSum));
    ok &= bool(m.Bind("physicsSum", &v.physicsSum));
    ok &= bool(m.Bind("sizeSum", &v.sizeSum));
    ok &= bool(m.Bind("rigged", &v.rigged));
    ok &= bool(m.Bind("probs", &v.probs));
    ok &= bool(m.Bind("footNote", &v.footNote));
    ok &= bool(m.Bind("upload", &v.upload));
    ok &= bool(m.Bind("footBad", &v.footBad));
    ok &= bool(m.Bind("retryOn", &v.retryOn));
    ok &= bool(m.Bind("reloadOn", &v.reloadOn));
    ok &= bool(m.Bind("againOn", &v.againOn));
    ok &= bool(m.Bind("uploadOn", &v.uploadOn));
    ok &= bool(m.Bind("others", &v.others));
    ok &= bool(m.Bind("othersOn", &v.othersOn));
    ok &= bool(m.Bind("sameOn", &v.sameOn));
    ok &= ssparts::bindEvent(m, "mev", dispatch);
    return ok;
}
} // namespace ssmodelv
