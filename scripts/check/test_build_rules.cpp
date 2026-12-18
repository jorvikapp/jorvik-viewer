// #703 Tests for Edit's shared rules (indra/newview/slbuildrules.h; decision 29, board 33): stepping through links and
// faces as classic's LLToolsSelectNextPartFace does, the Link and Faces rows' own stepping, the shape fields each type
// shows, grid modes, the tools' options and selection line, and value text.
#include "slbuildrules.h"

#include <cstdio>
#include <string>
#include <vector>

namespace
{
int gFailures = 0;
void expect(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what);
        ++gFailures;
    }
}
using namespace slbuild;

StepIn object(int links, int faces, int selected)
{
    StepIn in;
    for (int i = 0; i < links; ++i)
        in.links.push_back({ i == selected, false, faces });
    in.selectedCount = selected >= 0 ? 1 : 0;
    return in;
}

bool is(const StepOut& o, bool act, int link, int face)
{
    return o.act == act && o.link == link && o.face == face;
}

void stepping()
{
    StepIn in = object(1, 6, 0);
    in.faceTool = true;
    in.lastFace = 2;
    expect(is(step(in), true, 0, 3), "classic face tool: next face");

    in = object(3, 6, 0);
    in.faceTool   = true;
    in.editLinked = true;
    in.lastFace   = 5;
    expect(is(step(in), true, 1, 0), "classic face tool: past the last face, the next part's first face");

    in = object(1, 6, 0);
    in.faceTool = true;
    in.lastFace = 5;
    expect(is(step(in), true, 0, 0), "classic face tool, Edit linked off: past the last face wraps on the same part");
    in.faceTool = false;
    expect(!step(in).act, "classic: no face tool, Edit linked off, nothing to do");

    in = object(3, 6, 1);
    in.editLinked = true;
    expect(is(step(in), true, 2, -1), "classic Edit linked: next link");
    in = object(3, 6, 2);
    in.editLinked = true;
    expect(is(step(in), true, 0, -1), "classic Edit linked: wraps to the root");
    in = object(3, 6, 0);
    in.editLinked     = true;
    in.links[1].avatar = true;
    expect(is(step(in), true, 2, -1), "classic Edit linked: a sitting avatar is skipped");
    in = object(3, 6, 0);
    in.editLinked = true;
    in.dir        = StepDir::Previous;
    expect(is(step(in), true, 2, -1), "classic Edit linked: previous from the root wraps to the last link");

    in = object(3, 6, -1);
    in.editLinked        = true;
    in.links[1].selected = true;
    in.links[2].selected = true;
    in.selectedCount     = 2;
    expect(is(step(in), true, 1, -1), "classic, two links selected, next: the first selected");
    in.dir = StepDir::Previous;
    expect(is(step(in), true, 2, -1), "classic, two links selected, previous: the last selected");

    in = object(4, 6, 1);
    in.faceTool   = true;
    in.editLinked = true;
    in.mode       = StepMode::LinkOnly;
    expect(is(step(in), true, 2, -1), "LinkOnly with the face tool: the next link, whole");

    in = object(1, 6, 0);
    in.faceTool = true;
    in.lastFace = 5;
    in.mode     = StepMode::FaceOnly;
    StepOut o   = step(in);
    expect(is(o, false, 0, 5), "FaceOnly: stops at the last face");
    in.lastFace = 3;
    expect(is(step(in), true, 0, 4), "FaceOnly: next face");

    in = object(3, 6, 0);
    in.editLinked = true;
    in.include    = true;
    o             = step(in);
    expect(o.act && o.add && o.link == 1, "include adds to the selection");
    in.include = false;
    expect(!step(in).add, "without include the selection is replaced");
}

void shapes()
{
    ShapeFields f = shapeFields(Shape::Sphere, Hole::Same);
    expect(!f.topSize && !f.topShear && f.advancedCut && f.cutIsDimple && !f.cutIsSlice, "sphere: no top size or shear, dimple");
    expect(f.twistMin == -360.f && f.twistMax == 360.f, "sphere: twist -360 to 360");
    f = shapeFields(Shape::Torus, Hole::Same);
    expect(f.sizeIsHole && f.skew && f.taper && f.radiusOffset && f.revolutions && f.topSize, "torus: hole size, skew, taper, radius offset, revolutions");
    f = shapeFields(Shape::Sculpt, Hole::Same);
    expect(f.sculptMap && !f.cut && !f.hollow && !f.twist && !f.topSize && !f.topShear && !f.advancedCut && !f.taper && !f.skew &&
               !f.radiusOffset && !f.revolutions,
           "sculpt: only the sculpt map");
    f = shapeFields(Shape::Mesh, Hole::Same);
    expect(!f.sculptMap && !f.cut && !f.hollow && !f.twist && !f.topSize && !f.topShear && !f.advancedCut && !f.taper && !f.skew &&
               !f.radiusOffset && !f.revolutions,
           "mesh: no fields");
    f = shapeFields(Shape::Box, Hole::Same);
    expect(f.cutIsSlice && f.twistMin == -180.f && f.twistMax == 180.f && !f.sizeIsHole, "box: slice, linear twist, taper");
    expect(shapeFields(Shape::Cylinder, Hole::Square).hollowMax == 70.f, "cylinder, square hole: hollow up to 70");
    expect(shapeFields(Shape::Box, Hole::Square).hollowMax == 95.f, "box, square hole: hollow up to 95");
    expect(shapeFields(Shape::Cylinder, Hole::Circle).hollowMax == 95.f, "cylinder, circle hole: hollow up to 95");
}

void tools()
{
    expect(gridModes(SelectKind::World) == std::vector<std::string>({ "World", "Local", "Reference" }), "grid modes in the world");
    expect(gridModes(SelectKind::Attachment) == std::vector<std::string>({ "Attachment", "Local", "Reference" }), "grid modes on an attachment");
    expect(gridModes(SelectKind::Hud) == std::vector<std::string>({ "Screen", "Local" }), "grid modes on a HUD");
    // the snap now: a 0.5 m step, 1000 px per meter at 1 m, 10 m away: 0.5*1000/(10*3) = 16.7 -> 16 divisions
    expect(std::fabs(snapStepNow(0.5f, 1000.f, 10.f, 32) - 0.5f / 16.f) < 1e-6f, "close: 1/16 of the step");
    expect(std::fabs(snapStepNow(0.5f, 1000.f, 10.f, 4) - 0.125f) < 1e-6f, "finest 1/4 caps it");
    expect(std::fabs(snapStepNow(0.5f, 1000.f, 10.f, 1) - 0.5f) < 1e-6f, "finer up close off: the step");
    expect(std::fabs(snapStepNow(0.5f, 1000.f, 1000.f, 32) - 4.f) < 1e-6f, "far: coarser, 4 steps");
    expect(std::fabs(snapStepNow(0.5f, 1000.f, 100000.f, 32) - 16.f) < 1e-6f, "very far: at most 32 steps");
    expect(snapStepNow(0.5f, 0.f, 10.f, 32) == 0.5f && snapStepNow(0.5f, 1000.f, 0.f, 32) == 0.5f, "no camera: the step");
    expect(snapText(0.125f) == "0.125" && snapText(0.5f) == "0.5" && snapText(2.f) == "2" && snapText(0.015625f) == "0.0156", "snap text");

    Options o = options(Tool::Move);
    expect(o.grid && o.snap && o.editLinked && o.gridLink && !o.bothSides && !o.stretchTextures && o.hint.empty(), "Move's options");
    o = options(Tool::Stretch);
    expect(o.grid && o.snap && o.editLinked && o.gridLink && o.bothSides && o.stretchTextures, "Stretch adds Both sides, Stretch textures");
    o = options(Tool::Face);
    expect(!o.grid && !o.snap && !o.editLinked && o.hint.empty(), "Face: no options (it is a scope: Linkset | Link | Face)");
    o = options(Tool::Align);
    expect(!o.grid && !o.editLinked && o.hint == "Click an arrow to line up on that side. Shift+click: no overlap.", "Align: the hint only");

    expect(scopeOf(false, false) == Scope::Linkset && scopeOf(false, true) == Scope::Link, "Edit linked picks Linkset or Link");
    expect(scopeOf(true, false) == Scope::Face && scopeOf(true, true) == Scope::Face, "the Face tool is the Face scope");
    expect(!scopeSteps(Scope::Linkset) && scopeSteps(Scope::Link) && scopeSteps(Scope::Face), "arrows step links and faces, not linksets");
    expect(facesLabel({ 2 }) == "Face 2", "one face");
    expect(facesLabel({ 2, 4 }) == "Faces 2, 4", "two faces by number");
    expect(facesLabel({ 2, 4, 5 }) == "Faces 2, 4, 5", "three faces by number");
    expect(facesLabel({ 1, 2, 3, 4, 5, 6, 7 }) == "7 faces", "more: a count");
    expect(facesLabel({}) == "No face", "none");
}

void values()
{
    expect(number(22.875, 3, "m") == "22.875 m", "number: 3 decimals and meters");
    expect(number(12.5, 2, "°") == "12.50°", "number: degrees sit on the number");
    expect(number(-0.0001, 3, "m") == "0.000 m", "number: no negative zero");
    expect(mixedOr({ 1.0, 1.0004 }, 3, "m") == "1.000 m", "mixedOr: within half the last digit");
    expect(mixedOr({ 1.0, 1.2 }, 3, "m") == "mixed", "mixedOr: differing values");
}
void model()
{
    const std::vector<Vec3> three = { { 1, 2, 3 }, { 4, 5, 6 }, { 7, 8, 9 } };
    const std::vector<Vec3> typed = applyAxis(three, 2, 22.875);
    bool kept = true;
    for (size_t i = 0; i < three.size(); ++i)
        kept = kept && typed[i].x == three[i].x && typed[i].y == three[i].y && typed[i].z == 22.875;
    expect(kept, "applyAxis: Z typed on three objects, X and Y keep their own values");
    expect(applyAxis(three, 3, 1.0)[0].x == 1, "applyAxis: no such axis changes nothing");

    FieldLocks f = fieldsLocked({ true, false, false });
    expect(f.behaviour && f.shape && f.why == "You can't modify this object", "no-mod: behavior and shape read-only, the no-mod reason");
    expect(!f.row[0] && f.row[1] && !f.row[2] && f.rowWhy[1] == "You can't modify this object" && f.placement,
           "no-mod but movable: Position and Rotation stay editable (classic: canMove), Size is read-only (canScale)");
    f = fieldsLocked({ false, true, false });
    expect(f.row[0] && !f.row[1] && f.row[2] && f.rowWhy[0] == "You can't move this object" && !f.behaviour,
           "no-move: Position and Rotation read-only, Size editable");
    f = fieldsLocked({ true, true, true });
    expect(f.row[0] && f.row[1] && f.row[2] && f.rowWhy[0] == "This object is locked" && f.rowWhy[1] == "This object is locked",
           "locked: every Placement row read-only, the lock the reason");
    f = fieldsLocked({ false, false, false });
    expect(!f.placement && !f.row[0] && !f.row[1] && !f.row[2] && !f.behaviour && !f.shape && f.why.empty(),
           "your own, unlocked: nothing read-only");

    {
        Snapshot was, is;
        was.objects.resize(2);
        was.objects[0].physical = true;
        was.objects[0].locked   = true;
        is = was;
        is.objects[0].physical = false;
        is.objects[0].locked   = false;
        is.objects[1].phantom  = true;
        FlagResets fr = flagResets(was, is);
        expect(fr.flags.size() == 2 && fr.flags[0].object == 0 && fr.flags[0].flag == FlagKind::Physical && fr.flags[0].value &&
                   fr.flags[1].object == 1 && fr.flags[1].flag == FlagKind::Phantom && !fr.flags[1].value,
               "flagResets: each object gets its own Physical / Phantom back, not the first object's");
        expect(!fr.lockKnown, "flagResets: locks that differed across the objects are not reset selection-wide");
        is.objects[1].locked = was.objects[1].locked = true;
        fr = flagResets(was, is);
        expect(fr.lockKnown && fr.lock, "flagResets: one lock for every object is reset");
    }

    Snapshot at;
    at.objects.resize(2);
    at.objects[0].position = { 10, 10, 22 };
    at.objects[1].position = { 12, 10, 22 };
    Snapshot now = at;
    expect(changedCount(at, now) == 0, "changedCount: nothing changed");
    now.objects[1].position.z = 23;
    expect(changedCount(at, now) == 1, "changedCount: one position moved");
    now.objects[0].phantom = true;
    expect(changedCount(at, now) == 2, "changedCount: a flag counts");
}
void general()
{
    const int all = kPermMove | kPermCopy | kPermModify | kPermTransfer;
    PermInput in;
    in.on.base = in.on.owner = in.on.next = all;
    in.you = all;
    in.canEdit = in.canSell = in.isOwner = true;
    PermGrid g = permsGrid(in);
    expect(g.groupShare.applies && g.anyoneMove.applies && g.anyoneCopy.applies && g.nextCopy.applies &&
               g.nextModify.applies && g.nextTransfer.applies,
           "permsGrid: full perms, all six cells apply");
    expect(g.owner == "You can move, copy, modify and transfer it.", "permsGrid: the owner sentence with full perms");
    expect(g.next == "The next owner may copy, modify and transfer it.", "permsGrid: the next sentence with full perms");

    PermInput noTransfer = in;
    noTransfer.on.owner = kPermMove | kPermCopy | kPermModify;
    g = permsGrid(noTransfer);
    expect(!g.nextCopy.applies && !g.nextModify.applies && !g.nextTransfer.applies, "permsGrid: no-transfer owner, no next-owner cells");
    expect(!g.anyoneCopy.applies && g.anyoneMove.applies, "permsGrid: Anyone Copy needs Copy and Transfer");

    PermInput board = in;
    board.on.next = kPermMove | kPermCopy | kPermModify;
    g = permsGrid(board);
    expect(g.next == "The next owner may copy and modify it, and cannot give it away.", "permsGrid: board 33b's next sentence");
    expect(g.nextCopy.on && g.nextModify.on && !g.nextTransfer.on, "permsGrid: board 33b's next-owner cells");

    PermInput mixed = in;
    mixed.mixed.everyone = kPermCopy;
    g = permsGrid(mixed);
    expect(g.anyoneCopy.mixed && !g.anyoneCopy.on, "permsGrid: mixed Anyone Copy reads mixed");
    expect(g.next == "Permissions differ across the selection.", "permsGrid: mixed, the mixed sentence");

    PermInput notMine = in;
    notMine.canEdit = notMine.canSell = notMine.isOwner = false;
    g = permsGrid(notMine);
    expect(g.anyoneMove.applies && !g.anyoneMove.settable, "permsGrid: someone else's object reads but does not set");

    SaleRules s = saleRules({ all, kPermMove | kPermModify | kPermTransfer, 0, 0, 0 }, true, 10);
    expect(s.canSell && s.kinds.size() == 2 && s.kinds[0] == SaleKind::Original && s.kinds[1] == SaleKind::Contents,
           "saleRules: no-copy, no Copy kind");
    expect(s.warning.empty(), "saleRules: a price, no warning");
    s = saleRules({ all, kPermMove | kPermModify | kPermTransfer, 0, 0, 0 }, true, 0);
    expect(s.canSell && !s.warning.empty(), "saleRules: L$0 is allowed, with a warning");
    s = saleRules({ all, kPermMove | kPermCopy, 0, 0, 0 }, true, 10);
    expect(!s.canSell && s.kinds.empty(), "saleRules: no transfer, no sale");

    const std::vector<ClickAction> c = clickActions();
    expect(c.size() == 8 && std::string(c[0].label) == "Touch (default)" && std::string(c[7].value) == "None",
           "clickActions: classic's list and order");
    expect(wholeNumber(2600) == "2,600" && wholeNumber(1250000) == "1,250,000" && wholeNumber(5) == "5",
           "wholeNumber: thousands separators");

    long long n = 0;
    expect(parseWholeNumber("1,500", n) && n == 1500, "parseWholeNumber: \"1,500\" is L$1500, not 1.5");
    expect(parseWholeNumber(wholeNumber(1250000), n) && n == 1250000, "parseWholeNumber: reads what wholeNumber shows");
    expect(parseWholeNumber(" L$ 25 ", n) && n == 25, "parseWholeNumber: the unit and spaces are ignored");
    expect(!parseWholeNumber("1.5", n) && !parseWholeNumber("-3", n) && !parseWholeNumber("mixed", n) && !parseWholeNumber("", n),
           "parseWholeNumber: a fraction, a negative, \"mixed\" or nothing is not a price");

    expect(printableNoPipeOk("Bedside candle (lit) ~#1") && printableNoPipeOk(""),
           "printableNoPipeOk: printable ASCII is accepted");
    expect(!printableNoPipeOk("a|b") && !printableNoPipeOk("caf\xC3\xA9") && !printableNoPipeOk("tab\there") && !printableNoPipeOk("\x7f"),
           "printableNoPipeOk: '|', non-ASCII and control characters are refused (classic validateASCIIPrintableNoPipe)");
    expect(!printableNoPipeOk("Bedside candle\xC3\xA9"), "printableNoPipeOk: one bad character refuses the whole text (a paste)");

    PriceInput pi;
    pi.ownersSame = pi.yours = pi.canTransfer = true;
    pi.numForSale = 3;
    pi.total      = 750;
    pi.individual = 250;
    SalePrice sp = salePrice(pi);
    expect(sp.send == 250 && sp.text == "250" && sp.editable, "salePrice: yours, three for sale: the price per object, not the total");
    pi.priceMixed = true;
    sp = salePrice(pi);
    expect(sp.send == kDefaultPrice && sp.text == "mixed" && sp.editable, "salePrice: mixed prices send classic's DEFAULT_PRICE");
    pi.priceMixed = false;
    pi.forSaleMixed = true;
    sp = salePrice(pi);
    expect(sp.send == kDefaultPrice && !sp.editable, "salePrice: some for sale and some not: mixed, the price not editable");
    pi = PriceInput{};
    pi.ownersSame = true;
    pi.numForSale = 2;
    pi.total = 600;
    pi.individual = 300;
    sp = salePrice(pi);
    expect(sp.text == "600" && !sp.editable, "salePrice: someone else's: the total shown, read-only");
    pi.numForSale = 0;
    expect(salePrice(pi).text.empty(), "salePrice: someone else's, none for sale: no price");
    pi.numForSale  = 2;
    pi.publicOwned = true;
    expect(salePrice(pi).text.empty(), "salePrice: a public object: no price");
    pi.publicOwned = false;
    pi.ownersSame = false;
    pi.numForSale = 2;
    expect(salePrice(pi).text.empty() && !salePrice(pi).editable, "salePrice: owners differ: no price");
}
void features()
{
    FeatureInput prim;
    prim.isVolume = prim.singleVolume = prim.pathLine = prim.isRoot = prim.singleRoot = prim.canModify = true;
    FeatureShown f = featuresShown(prim);
    expect(f.light && f.flexible && f.probe && f.physics && f.animatedMesh && f.lockedWhy.empty(), "featuresShown: a box shows every group");

    FeatureInput sculpt = prim;
    sculpt.isSculpt = true;
    expect(!featuresShown(sculpt).flexible, "featuresShown: a sculpt is never flexible");
    FeatureInput mesh = prim;
    mesh.isMesh = true;
    f = featuresShown(mesh);
    expect(f.animatedMesh && !f.flexible && !f.probe, "featuresShown: a mesh root, animated mesh, no flexible or probe");
    FeatureInput child = mesh;
    child.isRoot = false;
    expect(!featuresShown(child).animatedMesh, "featuresShown: a child link, no animated mesh");
    FeatureInput worn = prim;
    worn.isAttachment = true;
    expect(!featuresShown(worn).physics, "featuresShown: an attachment, no physics");
    FeatureInput noMod = prim;
    noMod.canModify = false;
    expect(featuresShown(noMod).lockedWhy == "You can't modify this object", "featuresShown: no-mod, the reason");

    const PhysicsPreset wood = materialPreset(3);
    expect(wood.gravity == 1.f && wood.friction == 0.6f && wood.density == 1000.f && wood.restitution == 0.5f,
           "materialPreset: Wood, as LLMaterialTable::basic");
    const PhysicsPreset glass = materialPreset(2);
    expect(glass.friction == 0.2f && glass.restitution == 0.7f, "materialPreset: Glass, as LLMaterialTable::basic");
    expect(materialNames().size() == 7 && materialNames()[3] == "Wood", "materialNames: classic's list without Light");
}
void texture()
{
    FaceInput face;
    TextureLocks l = textureLocks(face);
    expect(!l.all && !l.hideWater, "textureLocks: a plain face, nothing locked");
    FaceInput media = face;
    media.hasMedia = true;
    l = textureLocks(media);
    expect(!l.all && l.hideWater && l.hideWaterWhy == "This face shows media",
           "textureLocks: media, Hide water locked as classic, the material stays editable");
    FaceInput pbr = face;
    pbr.hasPbr = true;
    l = textureLocks(pbr);
    expect(!l.all && l.hideWater && l.hideWaterWhy == "A PBR material decides this", "textureLocks: PBR, Hide water locked");
    FaceInput water = face;
    water.hidesWater = true;
    l = textureLocks(water);
    expect(l.all && l.why == "This face hides water" && !l.hideWater,
           "textureLocks: a face that hides water, the rest locked, Hide water itself not");
    FaceInput noMod = pbr;
    noMod.canModify = false;
    l = textureLocks(noMod);
    expect(l.all && l.why == "You can't modify this object" && l.hideWater && l.hideWaterWhy == "You can't modify this object",
           "textureLocks: no-mod, all locked with the reason");

    std::vector<std::string> rows = placementRows(Side::BlinnPhong, face);
    expect(rows == std::vector<std::string>{ "Diffuse" }, "placementRows: Blinn-Phong, only Diffuse without other maps");
    FaceInput maps = face;
    maps.hasNormal = maps.hasSpecular = true;
    rows = placementRows(Side::BlinnPhong, maps);
    expect(rows == (std::vector<std::string>{ "Diffuse", "Normal", "Specular" }), "placementRows: Blinn-Phong with both maps");
    rows = placementRows(Side::PBR, face);
    expect(rows == (std::vector<std::string>{ "Base color", "Normal", "Metal-rough", "Emissive" }),
           "placementRows: PBR, the four maps of board 33j");
    expect(placementRowTip(0, true) == "Media on this face uses this row too" && placementRowTip(1, true).empty()
               && placementRowTip(0, false).empty(),
           "placementRowTip: only the first row, only with media");

    expect(alphaModeNames() == (std::vector<std::string>{ "None", "Alpha blending", "Alpha masking", "Emissive mask" }),
           "alphaModeNames: classic's list");
    AlphaView a = alphaView(2, true, false, 0.0);
    expect(a.mode == 2 && a.editable && a.cutoffShown, "alphaView: masking on an alpha texture, editable, cutoff shown");
    a = alphaView(2, false, false, 0.0);
    expect(a.mode == 0 && !a.editable && a.why == "This texture has no alpha channel" && !a.cutoffShown,
           "alphaView: no alpha channel, None and locked, as classic");
    a = alphaView(2, true, false, 30.0);
    expect(a.mode == 1 && !a.editable && a.why == "Transparency above 0 % needs Alpha blending" && !a.cutoffShown,
           "alphaView: transparency forces blending, as classic");
    a = alphaView(3, true, true, 0.0);
    expect(a.mode == 3 && !a.editable && a.why == "The texture hasn't loaded yet", "alphaView: missing asset, locked");
    a = alphaView(2, true, true, 30.0); // classic counts a missing texture as alpha, so transparency still forces blending
    expect(a.mode == 1 && !a.editable && a.why == "The texture hasn't loaded yet",
           "alphaView: missing asset with transparency reads Alpha blending, as classic");

    BlinnPhongExtras e = blinnPhongExtras(face);
    expect(!e.bumpUseTexture && !e.shinyUseTexture && !e.specularShown,
           "blinnPhongExtras: no maps, no Use texture, no Glossiness, Environment or specular tint");
    e = blinnPhongExtras(maps);
    expect(e.bumpUseTexture && e.shinyUseTexture && e.specularShown, "blinnPhongExtras: both maps");

    const std::vector<double> cur{ 2.0, 1.0, 0.5 };
    expect(placementApply(cur, 3.0, true, 1) == (std::vector<double>{ 3.0, 3.0, 3.0 }),
           "placementApply: synchronized, every map");
    expect(placementApply(cur, 3.0, false, 1) == (std::vector<double>{ 2.0, 3.0, 0.5 }),
           "placementApply: unsynchronized, that row only");
    expect(placementApply(cur, 3.0, false, 7) == cur, "placementApply: a row out of range changes nothing");
}
} // namespace

static void contentAndLinks()
{
    ContentLocks c = contentLocks({ 1, true, false, true });
    expect(c.show && c.canAdd && c.canDelete && c.line.empty(), "contentLocks: one modifiable object, loaded");
    c = contentLocks({ 2, true, false, true });
    expect(!c.show && !c.canAdd && c.line == "Select one object to see its contents", "contentLocks: several objects, one line");
    c = contentLocks({ 1, false, false, true });
    expect(c.show && !c.canAdd && !c.canDelete && c.line == "You can't modify this object", "contentLocks: no-mod refuses");
    c = contentLocks({ 1, true, false, false });
    expect(c.show && c.line == "Loading contents\xE2\x80\xA6", "contentLocks: not arrived yet");
    c = contentLocks({ 0, true, false, true });
    expect(!c.show, "contentLocks: nothing selected");

    expect(contentFooter(5, 2) == "5 items \xC2\xB7 2 scripts running", "contentFooter: plural");
    expect(contentFooter(1, 1) == "1 item \xC2\xB7 1 script running", "contentFooter: singular");
    expect(contentFooter(3, 0) == "3 items", "contentFooter: no running part");
    expect(contentFooter(0, 0) == "0 items", "contentFooter: empty");

    expect(linkFilter("", 3, "Flame", ""), "linkFilter: empty query matches");
    expect(linkFilter("2", 2, "Candle", ""), "linkFilter: link number");
    expect(!linkFilter("2", 3, "Candle", ""), "linkFilter: other link number");
    expect(linkFilter("2", 5, "Shelf 2", ""), "linkFilter: a digit in the name");
    expect(linkFilter("fla", 3, "Flame", ""), "linkFilter: case-insensitive name");
    expect(linkFilter("wick", 2, "Candle", "Has a WICK"), "linkFilter: description");
    expect(!linkFilter("oak", 2, "Candle", "wax"), "linkFilter: no match");

    expect(alphaWord(0) == "None" && alphaWord(1) == "Blend" && alphaWord(2) == "Mask" && alphaWord(3) == "Emissive",
           "alphaWord: classic's order");
}

void land()
{
    expect(brushes().size() == 7 && brushes()[0] == Brush::Flatten && brushes()[6] == Brush::SetHeight, "brushes: classic's seven in its order");
    for (int i = 0; i < 7; ++i)
        expect(brushIndex(brushOf(i)) == i && brushOf(i) == brushes()[size_t(i)], "brushes: RadioLandBrushAction's index round-trips");
    expect(brushOf(9) == Brush::Flatten && brushOf(-1) == Brush::Flatten, "brushOf: out of range reads as Flatten");
    expect(brushVerb(Brush::Raise) == "raising" && brushVerb(Brush::SetHeight) == "setting the height" && brushVerb(Brush::Smooth) == "smoothing",
           "brushVerb");
    expect(brushLabel(Brush::SetHeight) == "Set height" && brushLabel(Brush::Roughen) == "Roughen", "brushLabel");
    expect(brushWorldLabel(4.0, Brush::Raise) == "4 m \xC2\xB7 hold to keep raising", "brushWorldLabel: 4 m raising");

    expect(clampBrushSize(0.2) == 1.0 && clampBrushSize(30.0) == 11.0 && clampBrushSize(3.6) == 4.0, "brush size: 1 to 11, whole meters");
    expect(clampBrushForce(0.0) == 0.1 && clampBrushForce(500.0) == 100.0 && clampBrushForce(1.5) == 1.5, "brush force: 0.1 to 100");
    expect(std::fabs(forceToSlider(0.1)) < 1e-9 && std::fabs(forceToSlider(100.0) - 1.0) < 1e-9, "force slider: the ends");
    expect(std::fabs(sliderToForce(forceToSlider(1.0)) - 1.0) < 1e-9 && std::fabs(sliderToForce(0.0) - 0.1) < 1e-9, "force slider: round trip, classic's log scale");

    ParcelInput p;
    p.parcelName = "Meadow";
    expect(!terraformAllowed(p).allowed && terraformAllowed(p).line == "Terraforming is turned off here" &&
               terraformAllowed(p).reason == "You are not allowed to terraform parcel Meadow.",
           "terraform: a stranger's parcel is refused with classic's reason");
    p.groupMayTerraform = true;
    expect(!terraformAllowed(p).allowed, "terraform: a group's parcel, not in the group");
    p.inGroup = true;
    expect(terraformAllowed(p).allowed && terraformAllowed(p).line == "You can change the terrain on this parcel" &&
               terraformAllowed(p).reason.empty(),
           "terraform: a group member");
    p = ParcelInput();
    p.parcelKnown = false;
    expect(terraformAllowed(p).allowed, "terraform: parcel not known yet, the server decides");
    p = ParcelInput();
    p.isOwner = true;
    expect(terraformAllowed(p).allowed, "terraform: the owner");
    p = ParcelInput();
    p.everyoneMayTerraform = true;
    expect(terraformAllowed(p).allowed, "terraform: the parcel's Edit terrain flag");
    p = ParcelInput();
    p.estateManager = true;
    expect(terraformAllowed(p).allowed, "terraform: an estate manager");
    p.regionBlocksTerraform = true;
    expect(terraformAllowed(p).allowed, "terraform: an estate manager past the region's switch");
    p = ParcelInput();
    p.isOwner = true;
    p.regionBlocksTerraform = true;
    p.regionName = "Ahern";
    expect(!terraformAllowed(p).allowed && terraformAllowed(p).line == "Terraforming is turned off here" &&
               terraformAllowed(p).reason == "The region Ahern does not allow terraforming.",
           "terraform: the region's switch beats the owner, with classic's reason");
    expect(std::string(brushIcon(Brush::Flatten)) == "NewUI_BrushFlatten_Icon" && std::string(brushIcon(Brush::SetHeight)) == "NewUI_BrushSetHeight_Icon" &&
               std::string(brushIcon(Brush::Roughen)) == "NewUI_BrushRoughen_Icon",
           "brushIcon names the set's textures");

    p = ParcelInput();
    p.ownsAll = p.ownsSome = p.canDivide = p.canRelease = true;
    LandActions a = landActions(p);
    expect(a.subdivide && !a.join && !a.buy && a.abandon, "actions: an area inside your parcel");
    p.wholeParcel = true;
    expect(!landActions(p).subdivide, "actions: a whole parcel cannot be subdivided");
    p = ParcelInput();
    p.ownsAll = p.ownsSome = p.canDivide = true;
    p.parcelsInSelection = 2;
    a = landActions(p);
    expect(a.join && !a.subdivide, "actions: two of your parcels join");
    p.ownsAll = false; // one of the two is not yours
    a = landActions(p);
    expect(!a.join && !a.subdivide, "actions: a mixed-owner selection: no Join, no Subdivide");
    p = ParcelInput();
    p.forSaleToYou = true;
    a = landActions(p);
    expect(a.buy && !a.subdivide && !a.join && !a.abandon, "actions: land for sale to you: Buy only");
    p = ParcelInput();
    p.estateManager = true;
    p.canDivide = true;
    expect(landActions(p).subdivide, "actions: an estate manager may subdivide what classic lets them");
    expect(!landActions(ParcelInput()).subdivide && !landActions(ParcelInput()).abandon, "actions: a visitor has none");

    expect(areaLine(512, 1024) == "512 m\xC2\xB2 of 1,024 m\xC2\xB2", "areaLine: thousands separators");
    expect(areaLabel(512) == "512 m\xC2\xB2" && sizeLabel(32, 16) == "32 \xC3\x97 16 m", "world labels while dragging");
    expect(objectsLine(312, 1500) == "Objects on this parcel: 312 of 1,500", "objectsLine");
}

// The footer's land impact card (owner, 2026-12-14): the region's three weights and the parcel, as the classic Object
// Weights floater gives them
void impactCardTests()
{
    expect(impactCard({Weights::Have, 15.24f, 3.1f, 1.5f}, 412, 937)
               == "Download 15.2 \xC2\xB7 physics 3.1 \xC2\xB7 server 1.5. Objects on this parcel: 412 of 937",
           "impact card: the weights and the parcel");
    expect(impactCard({Weights::Asking, 0.f, 0.f, 0.f}, 1200, 1500)
               == "Asking the region for the download, physics and server weights. Objects on this parcel: 1,200 of 1,500",
           "impact card: asking");
    expect(impactCard({Weights::Failed, 0.f, 0.f, 0.f}, -1, -1) == "The region did not send the download, physics and server weights.",
           "impact card: no answer, the parcel unknown (the selection crosses parcels)");
    expect(impactCard({Weights::Have, 2.f, 0.5f, 0.2f}, -1, -1) == "Download 2.0 \xC2\xB7 physics 0.5 \xC2\xB7 server 0.2.",
           "impact card: one decimal each");
}

int main()
{
    impactCardTests();
    stepping();
    shapes();
    tools();
    values();
    model();
    general();
    features();
    texture();
    contentAndLinks();
    land();
    if (gFailures)
    {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("build rules: ok\n");
    return 0;
}
