// #703 Tests for the item Properties window's rules (indra/newview/ssnewuiitempropsrules.h, boards 39 and 39b): what each
// control shows and whether it can change as classic's item panel decides it, merged over several items (on / off / mixed),
// which items a change reaches and the note that names the skipped ones, the sale a For sale switch puts on, the kind,
// date, key and name lines, the price and name a field takes.
#include "ssnewuiitempropsrules.h"

#include <cstdio>
#include <string>
#include <vector>

namespace
{
int gFailures = 0;
void expect(bool ok, const std::string& what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what.c_str());
        ++gFailures;
    }
}

using namespace ssitemprops;
constexpr int kFull = kPermModify | kPermCopy | kPermTransfer | kPermMove;

// One of your own full-permission objects, as classic's panel reads it.
Item mine(const char* name)
{
    Item i;
    i.name          = name;
    i.kind          = Kind::Object;
    i.base = i.owner = kFull;
    i.next          = kPermMove | kPermModify | kPermCopy;
    i.canManipulate = i.canSetSale = i.canTransfer = i.canSellCopy = i.canModify = true;
    i.object        = true;
    return i;
}
} // namespace

int main()
{
    // ---- one item: classic's enables ----
    {
        Item lantern = mine("Brass lantern");
        Can  c       = can(lantern);
        expect(c.permsShown && c.shareShown && c.name && c.desc && c.share && c.anyone, "own item: everything shows and changes");
        expect(c.nextModify && c.nextCopy && c.nextTransfer && c.forSale && !c.sale, "own item: next owner and For sale; Sell only when for sale");
        lantern.saleType = int(SaleKind::Copy);
        expect(can(lantern).sale, "for sale: Sell and Price change");

        Item noMod = mine("Velvet throw");
        noMod.owner &= ~kPermModify;
        noMod.canModify = false;
        expect(!can(noMod).name && !can(noMod).desc, "no-modify: name and description locked");
        expect(can(noMod).share && can(noMod).nextCopy, "no-modify: classic still lets you share it and set the next owner");

        Item noTrans = mine("Gift");
        noTrans.owner &= ~kPermTransfer;
        noTrans.canTransfer = false;
        expect(!can(noTrans).forSale && !can(noTrans).nextModify && !can(noTrans).anyone, "no-transfer: no sale, no next owner, no Anyone");

        Item card = mine("Calling card");
        card.kind           = Kind::CallingCard;
        card.cannotRestrict = true;
        expect(!can(card).permsShown && !can(card).name && can(card).desc, "calling card: no permissions, not renamed");

        Item trash = mine("Old");
        trash.inTrash = true;
        expect(!can(trash).permsShown && !can(trash).desc, "in the Trash: nothing changes");

        Item settings = mine("Sky");
        settings.kind = Kind::Settings;
        expect(can(settings).permsShown && !can(settings).shareShown && !can(settings).nextCopy, "settings: no Group, Anyone or Selling; no next Copy");

        Item inObject = mine("Script");
        inObject.objModify = false;
        expect(!can(inObject).desc && !can(inObject).share && !can(inObject).forSale, "an object you can't modify: its contents stay");

        Item link = mine("Link");
        link.link = true;
        expect(!can(link).share && !can(link).anyone, "a link: its sharing is its target's");

        Item baseNoCopy = mine("Original only");
        baseNoCopy.base &= ~kPermCopy;
        expect(!can(baseNoCopy).nextCopy && can(baseNoCopy).nextModify, "next owner Copy needs the base's Copy");
        Item nextNoCopy = mine("No copy next");
        nextNoCopy.next &= ~kPermCopy;
        expect(!can(nextNoCopy).nextTransfer, "next owner Transfer needs next owner Copy (classic)");
    }

    // ---- one item: what shows ----
    {
        Item lantern     = mine("Brass lantern");
        lantern.everyone = kPermCopy;
        lantern.saleType = int(SaleKind::Copy);
        lantern.price    = 150;
        Shown s          = shown({ lantern });
        expect(!s.multi && s.title == "Brass lantern" && s.note.empty(), "one item: its name as the title, no note");
        expect(s.kind == "Object", "one item: its kind");
        expect(s.anyone.on && !s.anyone.mixed && s.anyone.enabled, "Anyone on");
        expect(!s.share.on && !s.share.mixed, "Group off");
        expect(s.you[0].on && s.you[1].on && s.you[2].on && !s.you[0].enabled, "You: your rights, never enabled");
        expect(s.next[0].on && s.next[1].on && !s.next[2].on, "Next owner: modify and copy");
        expect(s.nextText == "The next owner may modify and copy it.", "the next owner's sentence: " + s.nextText);
        expect(s.forSale.on && s.saleKind == int(SaleKind::Copy) && s.price == "150" && s.saleEdit, "for sale: Copy at L$150");
        expect(s.contentsShown && s.rezNote, "an object: Contents and the rez note");
        lantern.price = 0;
        expect(shown({ lantern }).saleWarn == "At L$0 anyone can take it for free.", "L$0: the warning");
        lantern.group = kPermCopy; // (some of the three, not all: classic's tentative box)
        expect(shown({ lantern }).share.mixed, "a group with some of the three: mixed");
        Item tex = mine("loft_floor");
        tex.kind   = Kind::Texture;
        tex.object = false;
        expect(!shown({ tex }).contentsShown && !shown({ tex }).rezNote, "a texture: no Contents, no rez note");
        tex.next = 0;
        expect(nextLine(tex.next) == "The next owner can only use it.", "no rights for the next owner");
        expect(nextLine(kPermModify | kPermCopy | kPermTransfer) == "The next owner may modify, copy and transfer it.", "all three");
    }

    // ---- several items (board 39b) ----
    {
        Item a = mine("Brass lantern"), b = mine("Candle set"), c = mine("lantern_glass"), d = mine("loft_floor"), e = mine("Velvet throw");
        c.kind = d.kind = Kind::Texture;
        c.object = d.object = false;
        e.owner &= ~kPermModify;
        e.canModify = false;
        e.next &= ~kPermModify;
        a.group    = kPermCopy | kPermModify | kPermMove;
        a.saleType = int(SaleKind::Original);
        a.price    = 20;
        b.saleType = int(SaleKind::Copy);
        b.price    = 5;
        const std::vector<Item> five = { a, b, c, d, e };
        Shown s = shown(five);
        expect(s.multi && s.title == "5 items", "title: the count");
        expect(s.kind == "3 objects, 2 textures", "kind: counts, the most first: " + s.kind);
        expect(s.note == "Velvet throw is no-modify: changes skip it and go to the other 4.", "note: " + s.note);
        expect(s.share.mixed && !s.share.on, "Group mixed");
        expect(s.you[0].mixed && s.you[1].on && s.you[2].on, "You: Modify mixed, Copy and Transfer on");
        expect(s.next[0].mixed && s.next[1].on, "Next owner Modify mixed");
        expect(s.nextText == "A box you set goes to the 4 you can modify.", "next sentence: " + s.nextText);
        expect(s.forSale.mixed && s.saleKindMixed && s.priceMixed && s.price.empty(), "For sale, Sell and Price mixed");
        expect(!s.contentsShown, "textures in it: no Contents");
        const std::vector<size_t> to = targets(five, Field::Share);
        expect(to.size() == 4 && to.back() == 3, "a change skips the no-modify item");
        expect(targets(five, Field::Sale).size() == 2, "Sell and Price: the two for sale");

        Item f = mine("Gift");
        f.owner &= ~kPermTransfer;
        f.canTransfer = false;
        const std::string two = skipNote({ a, e, f });
        expect(two == "Velvet throw is no-modify: changes skip it and go to the other 2. Gift can't be transferred: For sale skips it.",
               "two notes: " + two);
        Item g = e, h = e;
        g.name = "Shawl";
        h.name = "Rug";
        expect(skipNote({ a, e, g, h }) == "Velvet throw, Shawl and 1 more are no-modify: changes skip them and go to the other 1.",
               "three named: " + skipNote({ a, e, g, h }));
        expect(skipNote({ e, g }) == "You can't modify any of these 2 items: nothing here can change.", "none modifiable");
        expect(targets({ e, g }, Field::Share).empty() && !shown({ e, g }).share.enabled, "none modifiable: nothing enabled");
        expect(skipNote({ a, b }).empty(), "all modifiable: no note");
        expect(shown({ a, b }).nextText == "The next owner may modify and copy it.", "agreeing items: the sentence");
    }

    // ---- a sale put on ----
    {
        Item i = mine("x");
        expect(saleOn(i).type == int(SaleKind::Copy) && saleOn(i).price == 0, "on: Copy at L$0, as classic's field");
        i.canSellCopy = false;
        expect(saleOn(i).type == int(SaleKind::Original), "no copy to sell: Original");
        expect(saleKindFor(i, int(SaleKind::Copy)) == int(SaleKind::Original), "Copy chosen without copy: Original");
        i.object = false;
        expect(saleKindFor(i, int(SaleKind::Contents)) == int(SaleKind::Original), "Contents of a non-object: Original");
        Item j = mine("y");
        j.saleType = int(SaleKind::Contents);
        j.price    = 40;
        expect(saleOn(j).type == int(SaleKind::Contents) && saleOn(j).price == 40, "already for sale: kept");
        expect(clicked(Box{ false, true, true }) && clicked(Box{ false, false, true }) && !clicked(Box{ true, false, true }),
               "a click: mixed and off go on, on goes off");
    }

    // ---- words ----
    {
        expect(kindLine({ Kind::Notecard }) == "Notecard" && kindLine({ Kind::Object, Kind::Notecard }) == "1 object, 1 notecard",
               "kind words: " + kindLine({ Kind::Object, Kind::Notecard }));
        expect(kindOf(kItWearable, true) == Kind::BodyPart && kindOf(kItWearable, false) == Kind::Clothing && kindOf(kItMesh, false) == Kind::Object,
               "kinds from the inventory type");
        Stamp s;
        s.known = true, s.year = 2026, s.month = 12, s.day = 9, s.hour = 20, s.minute = 14;
        expect(dateText(s) == "Dec 9, 2026, 8:14 PM", "date: " + dateText(s));
        Stamp m = s;
        m.hour = 0, m.minute = 5;
        expect(dateText(m) == "Dec 9, 2026, 12:05 AM", "midnight: " + dateText(m));
        Stamp lo = s;
        lo.month = 11, lo.day = 30;
        expect(dateRange({ s, lo }) == "Nov 30 to Dec 9, 2026", "range: " + dateRange({ s, lo }));
        Stamp old = s;
        old.year = 2025;
        expect(dateRange({ s, old }) == "Dec 9, 2025 to Dec 9, 2026", "range over years: " + dateRange({ s, old }));
        expect(dateRange({ s, m }) == "Dec 9, 2026", "one day");
        expect(dateText(Stamp()) == "Unknown" && dateRange({ Stamp(), Stamp() }) == "Unknown", "no date: Unknown");
        expect(shortKey("4c1d07e2-1234-5678-9abc-def0c2e19a3f") == "4c1d07e2-\xE2\x80\xA6-c2e19a3f", "short key");
        expect(namesLine({ "Wren", "Juniper", "Wren" }) == "Wren, Juniper", "names: distinct");
        expect(namesLine({ "A", "B", "C", "D" }) == "A, B and 2 more", "names: two and a count");
        expect(namesLine({ "You" }) == "You", "one name");
    }

    // ---- fields ----
    {
        int p = -1;
        expect(parsePrice("150", p) && p == 150, "price");
        expect(parsePrice(" L$25 ", p) && p == 25, "price with L$");
        expect(parsePrice("0", p) && p == 0, "price 0");
        expect(!parsePrice("", p) && !parsePrice("-5", p) && !parsePrice("1.5", p) && !parsePrice("12a", p) && !parsePrice("1000000000", p),
               "bad prices are refused");
        expect(nameOk("Brass lantern") && !nameOk("") && !nameOk("   ") && !nameOk("a|b") && !nameOk(std::string(64, 'x')) &&
                   !nameOk("caf\xC3\xA9"),
               "names: printable ASCII, no |, 1 to 63");
        expect(failedLine(0, 3).empty() && failedLine(2, 4) == "2 of 4 could not be changed. Try again." &&
                   failedLine(1, 1) == "It could not be changed. Try again." && wentBackLine(0).empty() &&
                   wentBackLine(1) == "One item could not be saved and is back as it was. Try again." &&
                   wentBackLine(12) == "12 items could not be saved and are back as they were. Try again." &&
                   savingName(Field::NextCopy, 144) == "Next owner Copy, 144 items" &&
                   savingName(Field::Name, 1) == "Name, 1 item",
               "a partial failure");
    }

    // ---- a click on a mixed box: the value comes from the items it reaches (review M7) ----
    {
        Item kept = mine("Velvet throw"); // no-modify, not shared: skipped by a change
        kept.owner &= ~kPermModify;
        kept.canModify = false;
        Item shared = mine("Brass lantern"); // editable, already shared
        shared.group = kPermCopy | kPermModify | kPermMove;
        const std::vector<Item> both = { kept, shared };
        const Shown s = shown(both);
        expect(s.share.mixed && s.share.enabled, "mixed Group box over a skipped item");
        expect(!clickTo(both, Field::Share), "mixed, every item it reaches already shared: the click unshares them");
        const std::vector<Item> back = { kept, mine("Gift") };
        expect(clickTo(back, Field::Share), "an item it reaches not shared: the click shares");
        expect(clickTo({ mine("One") }, Field::ForSale) && !clickTo({ shared }, Field::Share), "one item: as the box shows");
    }

    // ---- an object's contents while they reload (review I1) ----
    {
        ContentsStep st = contentsStep(true, false, false);
        expect(!st.ask && !st.asked, "found: nothing asked");
        st = contentsStep(false, false, st.asked); // a change reloads them
        expect(st.ask && st.asked && st.coming, "first change: asked again, still coming");
        st = contentsStep(false, true, st.asked);
        expect(!st.ask && st.coming, "on their way");
        st = contentsStep(true, false, st.asked);
        expect(!st.asked, "back: the next reload is asked again");
        st = contentsStep(false, false, st.asked); // the second change
        expect(st.ask && st.coming, "second change: asked again, the window stays");
        st = contentsStep(false, false, contentsStep(false, true, st.asked).asked);
        expect(!st.ask && !st.coming, "came back without the item: gone");
    }

    // ---- the description's byte limit on a character boundary (review M2) ----
    {
        std::string e;
        for (int i = 0; i < 64; ++i)
            e += "\xC3\xA9"; // 128 bytes
        const std::string cut = cutUtf8(e, 127);
        expect(cut.size() == 126 && cut == e.substr(0, 126), "a two-byte character is never split");
        expect(cutUtf8("abc", 127) == "abc" && cutUtf8("abcdef", 3) == "abc", "ASCII cut as before");
        expect(cutUtf8("ab\xE2\x80\xA6", 4) == "ab", "a three-byte character is left out whole");
    }

    if (gFailures)
    {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("item properties rules: all passed\n");
    return 0;
}
