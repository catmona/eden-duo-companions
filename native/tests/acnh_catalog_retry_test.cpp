// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include <acnh_romfs.h>

#include "acnh_catalog.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

static int reads = 0;

namespace acnh {
Romfs::Romfs(std::string) {}
Romfs::~Romfs() = default;
bool Romfs::Read(std::string_view, std::vector<uint8_t>&) {
    ++reads;
    return false;
}
bool Romfs::Exists(std::string_view) {
    return false;
}
bool Romfs::Zstd(std::span<const uint8_t>, std::vector<uint8_t>&) {
    return false;
}
bool Romfs::SarcFind(const std::vector<uint8_t>&, std::string_view, std::vector<uint8_t>&) {
    return false;
}
std::shared_ptr<const Archive> Romfs::SarcFile(std::string_view) {
    return nullptr;
}
}

int main() {
    acnh::Romfs romfs{std::string{}};
    acnh::Catalog cat{romfs};
    for (int tick = 0; tick < 50; ++tick)
        CHECK(!cat.Table("InsectAppearParam"));
    CHECK(reads == 1);
    CHECK(!cat.Table("SeafoodAppearParam"));
    CHECK(reads == 2);
    std::this_thread::sleep_for(std::chrono::milliseconds{2100});
    CHECK(!cat.Table("InsectAppearParam"));
    CHECK(reads == 3);
    CHECK(cat.WeatherHours(1).empty());
    CHECK(reads == 5);
    for (int tick = 0; tick < 50; ++tick)
        CHECK(cat.WeatherHours(1).empty());
    CHECK(reads == 5);
    std::this_thread::sleep_for(std::chrono::milliseconds{2100});
    CHECK(cat.WeatherHours(1).empty());
    CHECK(reads == 7);
    std::printf("%s\n", fails ? "FAIL" : "acnh_catalog_retry_test ok");
    return fails ? 1 : 0;
}
