// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>
#include <initializer_list>
#include <string>

#include "acnh_ending.h"
#include "acnh_msbt.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

static std::u16string Tag(int group, int type, const std::u16string& args = {}) {
    return std::u16string{0x0E, static_cast<char16_t>(group), static_cast<char16_t>(type), static_cast<char16_t>(args.size() * 2)} + args;
}

static std::u16string Ending(std::initializer_list<std::u16string> forms) {
    std::u16string args;
    for (const auto& f : forms)
        args += static_cast<char16_t>(f.size() * 2), args += f;
    return Tag(50, 22, args);
}

static std::string Utf8(const char8_t* t) {
    return reinterpret_cast<const char*>(t);
}

int main() {
    using acnh::Msbt;
    const std::u16string attr = Tag(50, 0, {0x0103, 0xCD04});
    const std::u16string ru = attr + u"мал" + Ending({u"ый", u"ого", u"ому", u"ого"}) + u" дом" + Ending({u"", u"", u"у", u"а"});
    const std::u16string nl = attr + Ending({u"rood", u"rood", u"rood", u"rode"}) + u" huis";
    const std::u16string nl2 = attr + u"gr" + Ending({u"oot", u"", u"", u"ote"}) + u" huis";
    const std::u16string de = attr + u"Haus" + Ending({u"", u"", u"", u"es"});
    CHECK(Msbt::ToUtf8(ru) == Utf8(u8"малый дом"));
    CHECK(Msbt::ToUtf8(nl) == "rood huis");
    CHECK(Msbt::ToUtf8(nl2) == "groot huis");
    CHECK(Msbt::ToUtf8(de) == "Haus");
    CHECK(Msbt::ToUtf8(attr + u"house" + Tag(0, 3, u"zz")) == "house");
    CHECK(Msbt::ToUtf8(u"a" + Tag(50, 22) + u"b") == "ab");
    CHECK(Msbt::ToUtf8(u"a" + Tag(50, 22, {0x40, u'x'}) + u"b") == "ab");

    using namespace acnh::ending;
    CHECK(Form(acnh::Lang::EUnl, None, 0) == 0);
    CHECK(Form(acnh::Lang::EUnl, Indefinite, 0) == 0);
    CHECK(Form(acnh::Lang::EUnl, Definite, 0) == 3);
    CHECK(Form(acnh::Lang::EUru, None, 1) == 1 && Form(acnh::Lang::EUde, Definite, 2) == 2);
    std::printf(fails ? "FAIL %d\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
