// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "acnh_live_extra.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

using namespace acnh::live;

namespace {
constexpr uint64_t MainDat = 0x10000000;
constexpr int Early = 301, Night = 302;

struct Save {
    uint16_t early = 0, night = 0;
    bool up = true;
};

Save save;
}

namespace acnh::live {
bool Guest::Read(uint64_t at, void* out, size_t n) const {
    if (!save.up)
        return false;
    std::memset(out, 0, n);
    for (const auto& [uid, v] : {std::pair{Early, save.early}, std::pair{Night, save.night}})
        if (at == MainDat + 0x22ED00 + static_cast<uint64_t>(uid) * 2 && n == 2)
            std::memcpy(out, &v, sizeof v);
    return true;
}
uint64_t NowMs() {
    return 5000;
}
int Weekday(int, int, int) {
    return 0;
}
}

int main() {
    const EdenDsmodHostApi host{};
    const Guest g{host};
    LiveSnapshot s;
    s.save_ok = true;
    s.main_dat = MainDat;

    ExtraReader::Need daily;
    daily.daily = true;
    const auto sample = [&](ExtraSnapshot& out) {
        ExtraReader r;
        r.land_early_bird = Early;
        r.land_night_owl = Night;
        r.Sample(g, s, daily, out);
    };

    ExtraSnapshot x;
    save.night = 1;
    sample(x);
    CHECK(x.early_bird == 0);
    CHECK(x.night_owl == 1);

    save.night = 0;
    save.early = 1;
    sample(x);
    CHECK(x.early_bird == 1);
    CHECK(x.night_owl == 0);

    save.up = false;
    sample(x);
    CHECK(x.early_bird == -1);
    CHECK(x.night_owl == -1);

    save.up = true;
    sample(x);
    CHECK(x.early_bird == 1);
    s.save_ok = false;
    sample(x);
    CHECK(x.early_bird == -1);
    CHECK(x.night_owl == -1);

    if (!fails)
        std::puts("ACNH ordinance tests passed");
    return fails ? 1 : 0;
}
