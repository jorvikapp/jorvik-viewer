// #703 Tests for the layer editor's pure rules (indra/newview/ssnewuilayereditrules.h, decision 37, board 45b): the
// channels split by what the worn body shows, the folded line's words, the status line, the buttons, the tint's value.
#include "ssnewuilayereditrules.h"

#include <cstdio>
#include <string>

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
} // namespace

int main()
{
    using namespace sslayer;
    // a universal's eleven channels in bake order; a Blue-mode body reads Upper and Lower
    const std::vector<int> universal = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 };
    const Split blue = split(universal, { 1, 2 });
    expect(blue.onBody == std::vector<int>({ 1, 2 }) && blue.other.size() == 9, "split_blue_body");
    const Split green = split(universal, { 0, 1, 2, 6, 7, 8, 9, 10 });
    expect(green.onBody.size() == 8 && green.other == std::vector<int>({ 3, 4, 5 }), "split_green_body_keeps_bake_order");
    const Split none = split({ 0, 1, 2 }, { 6, 7 });
    expect(none.onBody.empty() && none.other.size() == 3, "split_nothing_on_body");
    expect(split({ 0, 1, 2 }, {}).onBody.empty(), "split_no_body");

    expect(otherCaption(9) == "9 your body does not show" && otherCaption(1) == "1 your body does not show", "other_caption");
    expect(onBodyEmpty(true) == "Your body shows none of this layer's channels" && onBodyEmpty(false) == "No worn mesh shows your bakes",
           "on_body_empty_says_why");

    expect(statusLine(0, true) == "Only you see these changes until you save", "status_changed");
    expect(statusLine(0, false) == "Up to date" && statusLine(1, false) == "Baking" && statusLine(3, false) == "Failed", "status_bake");

    const Buttons clean = buttons(false, false, true, true);
    expect(!clean.save && !clean.revert && clean.saveAs, "buttons_clean_save_off");
    const Buttons changed = buttons(true, false, true, true), renamed = buttons(false, true, true, false);
    expect(changed.save && changed.revert && renamed.save && renamed.revert && !renamed.saveAs, "buttons_changed_or_renamed");
    const Buttons gone = buttons(true, true, false, true);
    expect(!gone.save && !gone.revert && !gone.saveAs, "buttons_not_worn_all_off");

    expect(hex(0.478f, 0.290f, 0.188f) == "#7A4A30" && hex(1.f, 1.f, 1.f) == "#FFFFFF" && hex(-1.f, 2.f, 0.f) == "#00FF00", "tint_hex");
    expect(editable("skin") && editable("tattoo") && editable("universal") && !editable("shirt") && !editable("alpha"), "editable_kinds");

    if (gFailures)
        std::printf("%d failure(s)\n", gFailures);
    return gFailures ? 1 : 0;
}
