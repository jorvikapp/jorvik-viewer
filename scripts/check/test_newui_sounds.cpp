// Host test for indra/newview/ssnewuisoundrules.h: which press or click in the new interface plays which classic UI sound.
#include "ssnewuisoundrules.h"

#include <cstdio>

using namespace ssuisound;

static int gFails = 0;
static void expect(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what);
        ++gFails;
    }
}
static Node el(const char* tag, const char* classes = "", bool handler = false, const char* type = "", bool disabled = false)
{
    Node n;
    n.tag = tag; n.classes = classes; n.handler = handler; n.type = type; n.disabled = disabled;
    return n;
}

int main()
{
    // a button and the words inside it
    expect(onPress({ el("span"), el("div", "nbtn", true), el("div", "wbody", true) }) == Sound::Click, "a button's label clicks");
    expect(onPress({ el("button", "btn") }) == Sound::Click, "a <button> clicks without a handler attribute");
    // greyed out: silent, as classic's disabled buttons
    expect(onPress({ el("span"), el("div", "nbtn off", true) }) == Sound::None, "a greyed button is silent");
    expect(onPress({ el("div", "chip dis", true) }) == Sound::None, "dis is greyed too");
    expect(onPress({ el("button", "btn", false, "", true) }) == Sound::None, "a disabled <button> is silent");
    // fields: typing places, not buttons
    expect(onPress({ el("input", "bare", true, "text") }) == Sound::None, "a text field is silent");
    expect(onPress({ el("input", "bare", false, "") }) == Sound::None, "an input without a type is a text field");
    expect(onPress({ el("textarea") }) == Sound::None, "a text area is silent");
    expect(onPress({ el("input", "range", true, "range") }) == Sound::Click, "a slider clicks, as classic's");
    expect(onPress({ el("input", "", false, "checkbox") }) == Sound::Click, "a checkbox clicks");
    // a window's own surfaces: their handlers close menus or start drags, not presses
    expect(onPress({ el("div", "rows"), el("div", "wbody", true) }) == Sound::None, "the window body is silent");
    expect(onPress({ el("div", "viewport", true) }) == Sound::None, "a list's empty space is silent");
    expect(onPress({ el("div", "wframe", true) }) == Sound::None, "the frame is silent");
    expect(onPress({ el("div", "scrim", true) }) == Sound::None, "a scrim is silent");
    expect(onPress({ el("div"), el("div") }) == Sound::None, "nothing clickable: silent");
    // a list row clicks (classic's folder rows do)
    expect(onPress({ el("span", "nm"), el("div", "trow", true), el("div", "viewport", true) }) == Sound::Click, "a row clicks");
    // menu rows: silent on the press, the release sound when picked (classic's menus)
    expect(onPress({ el("div", "label"), el("div", "opt", true) }) == Sound::None, "a menu row's press is silent");
    expect(onClick({ el("div", "label"), el("div", "opt", true) }) == Sound::Release, "a menu row's pick plays the release");
    expect(onClick({ el("div", "opt off", true) }) == Sound::None, "a greyed menu row is silent");
    expect(onClick({ el("div", "opt off head", true) }) == Sound::None, "a menu heading is silent");
    expect(onClick({ el("div", "nbtn", true) }) == Sound::None, "a button sounded on its press already");
    expect(onPress({ el("div", "x"), el("div", "wbtn") }) == Sound::Click, "a window header's button clicks without a handler attribute");
    // class matching is by whole names
    expect(onPress({ el("div", "options", true) }) == Sound::Click, "options is not opt");
    expect(onPress({ el("div", "boff", true) }) == Sound::Click, "boff is not off");
    if (gFails)
        return 1;
    std::printf("ok\n");
    return 0;
}
