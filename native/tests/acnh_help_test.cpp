// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_help.h"

#include <cstdint>
#include <cstdio>
#include <map>

static int fails = 0;
#define CHECK(...)                                                                                 \
    do {                                                                                           \
        if (!(__VA_ARGS__)) {                                                                      \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #__VA_ARGS__);                      \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

struct Out {
    std::map<std::string, std::string> t;
    std::map<std::string, int64_t> i;
    void T(const std::string& k, const std::string& v) { t[k] = v; }
    void I(const std::string& k, int64_t v) { i[k] = v; }
};

int main() {
    using namespace acnh::help;
    const auto wide = [](const std::string& s) { return static_cast<int>(s.size()) * 14; };
    std::string text;
    for (int k = 0; k < 40; ++k)
        text += (k ? " " : "") + std::string(static_cast<size_t>(3 + k % 7), 'x');
    const Text f = Fit(text, wide);
    int lines = 1;
    std::string flat = f.words, line;
    for (char& c : flat)
        if (c == '\n') {
            ++lines;
            CHECK(wide(line) <= Wide);
            line.clear();
            c = ' ';
        } else
            line += c;
    CHECK(flat == text && lines == f.lines && lines > 1);
    CHECK(Fit("", wide).lines == 0 && Fit("one", wide).lines == 1);
    const Text run = Fit(std::string(90, 'x'), wide);
    CHECK(run.lines == 2 && run.words == std::string(57, 'x') + "\n" + std::string(33, 'x'));
    std::string kana;
    for (int k = 0; k < 30; ++k)
        kana += "あ";
    const Text ja = Fit("a " + kana, wide, 400);
    CHECK(ja.lines == 5 && ja.words.substr(0, 2) == "a\n" && ja.words.size() == 2 + kana.size() + 3);
    CHECK(Fit("one\ntwo", wide).lines == 2);
    CHECK(Fit(std::string(57 * 8, 'x'), wide).height == Fit(std::string(57 * 7, 'x'), wide).height);
    CHECK(Fit(std::string(57 * 8, 'x'), wide).height + 6 <= Room);
    Out a, b;
    Put(a, "x", "one", wide);
    Put(b, "x", text, wide);
    CHECK(b.i["help.x.by"] - b.i["help.x.dy"] - (a.i["help.x.by"] - a.i["help.x.dy"]) == (f.lines - 1) * Line);
    CHECK(a.i["help.x.dy"] > b.i["help.x.dy"] && b.i["help.x.dy"] >= 0 && f.height + 6 <= Room);
    CHECK((a.i["help.x.by"] + a.i["help.x.dy"]) / 2 + Top == Middle);
    std::printf(fails ? "FAIL %d\n" : "PASS acnh_help\n", fails);
    return fails != 0;
}
