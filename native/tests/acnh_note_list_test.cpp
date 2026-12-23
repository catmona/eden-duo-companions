// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>
#include <string>

#include "acnh_note_page.h"
#include "acnh_notebook.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

using namespace acnh::note;

static void Write(Notebook& b, char32_t first, int lines) {
    b.New();
    for (int i = 0; i <= lines; ++i) {
        if (i > 0)
            b.Key(first + static_cast<char32_t>(i - 1));
        if (i < lines)
            b.Key(Kind::Enter);
    }
}

static std::string Row(acnh::note::Page& p, Notebook& b, int64_t ms, int row) {
    p.Facts(b, ms);
    const std::string key = "note.w." + std::to_string(row) + ".t";
    for (const auto& [k, v] : p.texts)
        if (k == key)
            return v;
    return "?";
}

int main() {
    Notebook b;
    for (int slot = b.Begin(); slot;)
        slot = b.LoadIn(slot, 0);
    CHECK(b.Ready());
    acnh::note::Page p;
    p.Use([](const std::string& t) { return static_cast<int>(t.size()) * 30; }, [](char32_t) { return true; });
    p.Attach(b);
    Write(b, U'a', 9);
    Write(b, U'n', 6);
    b.OpenNote(0);
    int64_t ms = 1000;
    p.Open(b, ms);
    p.Do(b, "note_write", 0, ms += 1000);
    CHECK(Row(p, b, ms += 1000, 0) == "a");
    CHECK(p.Do(b, "note_wmore", 0, ms += 1000));
    CHECK(Row(p, b, ms += 1000, 0) == "e");
    CHECK(p.Do(b, "note_pick", 1, ms += 1000));
    CHECK(Row(p, b, ms += 1000, 0) == "n");
    CHECK(p.Do(b, "note_wtick", 0, ms += 1000));
    CHECK(b.Crossed(1, 0));

    p.Do(b, "note_pick", 0, ms += 1000);
    for (int k = 0; k < 4 && Row(p, b, ms += 1000, 0) != "e"; ++k)
        p.Do(b, "note_wmore", 0, ms);
    CHECK(p.Do(b, "note_bin", 0, ms += 1000));
    CHECK(p.Do(b, "note_bin", 1, ms += 1000));
    CHECK(b.Count() == 1 && b.Open() == 0);
    CHECK(Row(p, b, ms += 1000, 0) == "n");
    CHECK(p.Do(b, "note_wtick", 0, ms += 1000));
    CHECK(!b.Crossed(0, 0));
    std::printf(fails ? "FAIL %d\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
