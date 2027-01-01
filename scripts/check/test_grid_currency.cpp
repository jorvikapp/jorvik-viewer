// Rules of jvcurrency.h (run by checks/grid_currency.py).
#include "../../indra/llcommon/jvcurrency.h"

#include <cstdio>

static int failures = 0;
static void same(const std::string& got, const std::string& want)
{
    if (got != want)
    {
        ++failures;
        std::printf("FAIL: got \"%s\", want \"%s\"\n", got.c_str(), want.c_str());
    }
}

int main()
{
    using namespace JVCurrency;
    same(text("Buy L$ for L$5"), "Buy L$ for L$5");
    same(set("G$") ? "changed" : "", "changed");
    same(set("G$") ? "changed" : "", "");
    same(text("Buy L$ for L$[COST], L$/m, (L$)"), "Buy G$ for G$[COST], G$/m, (G$)");
    same(prefix() + "5", "G$5");
    same(text("XL$ tops, L$"), "XL$ tops, G$");
    same(set(" Globits ") ? "changed" : "", "changed");
    same(text("Buy L$ for L$5, L$[COST], L$ [COST], L$."), "Buy Globits for Globits 5, Globits [COST], Globits [COST], Globits.");
    same(prefix() + "5", "Globits 5");
    for (const char* bad : { "[COST]", "<b>", "{{x}}", "a&b", "a\nb", "a name far too long to be money", "   " })
        same(cleaned(bad), "");
    same(cleaned("\xE2\x82\xAC"), "\xE2\x82\xAC"); // the euro sign
    same(set("<b>") ? "changed" : "", "changed"); // unusable: back to L$
    same(symbol(), "L$");
    same(set("") ? "changed" : "", "");
    same(set("L$") ? "changed" : "", "");

    // The top bar, menus and price boxes: words already shown
    same(renamed("Buy L$", "L$", "G$"), "Buy G$");
    same(renamed("L$ [AMT]\nClick to refresh your L$ balance.", "L$", "G$"), "G$ [AMT]\nClick to refresh your G$ balance.");
    same(renamed("Sound (L$[COST])...", "L$", "Globits"), "Sound (Globits [COST])...");
    same(renamed("Buy G$...", "G$", "HG$"), "Buy HG$...");
    same(renamed("Buy G$", "G$", "L$"), "Buy L$");
    same(renamed("Buy L$, L$[COST]", "L$", "OS$"), "Buy OS$, OS$[COST]");
    same(renamed("Buy OS$, OS$5", "OS$", "G$"), "Buy G$, G$5");
    same(renamed("Sound (OS$[COST])", "OS$", "L$"), "Sound (L$[COST])");
    same(renamed("Product for Rod", "Rod", "L$"), "Product for L$");
    same(renamed("XL$ tops", "L$", "G$"), "XL$ tops");
    return failures ? 1 : 0;
}
