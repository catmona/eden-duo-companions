#include "acnh_nm_short.h"

#include <cstdio>
#include <string>

using namespace acnh;
static int fails = 0;
#define CHECK(...) do { if (!(__VA_ARGS__)) { std::printf("FAIL line %d: %s\n", __LINE__, #__VA_ARGS__); ++fails; } } while (0)

int main() {
    CHECK(NmShortKey("Sell Shells \xEE\x88\x9F") == "Sell Shells");
    CHECK(NmShortKey("  a   b ") == "a b");
    CHECK(NmShortKey("\xEF\xA3\xBF x") == "x");
    CHECK(NmShortKey("\xEF\xBC\x81") == "\xEF\xBC\x81");
    for (const NmShortEntry& e : kNmShortTitles) {
        CHECK(NmShortTitle(e.full) == e.shorter);
        CHECK(e.shorter.size() < e.full.size() + 4);
        CHECK(e.shorter.find("...") == std::string_view::npos && e.shorter.find("\xE2\x80\xA6") == std::string_view::npos);
    }
    CHECK(NmShortTitle("not a title").empty());
    CHECK(NmShortTitle("Queen Alexandra's birdwing") == "Queen Alexandra");
    CHECK(NmShortTitle("Access Your Wardrobe and Change Your Look") == "Change Your Look");
    const std::u16string tag125 = {0x0E, 125, 2, 2, 0xCD00};
    const std::u16string es = u"Caza " + std::u16string{0x0E, 50, 2, 0} + tag125 + u".";
    CHECK(NmShortItemMessage(es, false) == u"Caza " + tag125);
    CHECK(NmShortItemMessage(es, true) == std::u16string{0x0E, 50, 3, 0} + tag125);
    const std::u16string g17 = {0x0E, 50, 17, 10, 1, 2, 3, 4, 5};
    const std::u16string c23 = {0x0E, 50, 23, 2, 0xCD01};
    const std::u16string de = u"Fange " + g17 + u" " + c23 + tag125;
    CHECK(NmShortItemMessage(de, false) == u"Fange " + c23 + tag125);
    const std::u16string ruby = {0x0E, 0, 0, 4, 6, 0x3070};
    CHECK(NmShortItemMessage(tag125 + ruby + u"捕獲キャンペーン", false) == tag125 + u"捕獲");
    CHECK(NmShortItemMessage(u"捕獲" + tag125 + u"活動", false) == u"捕獲" + tag125);
    std::printf("%s (%d failures)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
