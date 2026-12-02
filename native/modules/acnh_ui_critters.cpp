// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Critters page: the ruled sheet, its critters and the active hours bar (ui/crit/<piece>).
//   ui/crit/rule?w&h          one cell of the sheet: a 1 px line all round, so joined cells share one
//   ui/crit/sheet?w&h         the paper under the cells with the frame that closes the sheet
//   ui/crit/sel?w&h           the selected cell: light fill, dark rounded frame inside the cell
//   ui/crit/pic/<k>/<uid>?w&h the critter cropped to its drawing and as large as the cell allows
//   ui/crit/plate?w&cw&h      the name plate, w wide in the middle of a canvas cw wide
//   ui/crit/ring?w&h&c        an open capsule (the current month)
//   ui/crit/hours?m&w&h       the 0 - 24 bar; bit n of m (hex) = active from n to n + 1
//   ui/crit/now?w&h           the marker of the current time
#include "acnh_catalog.h"
#include "acnh_draw.h"
#include "acnh_types.h"
#include "acnh_ui_art.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace acnh {

namespace {
constexpr Rgba Ink{75, 67, 53, 255}, Paper{255, 251, 231, 255}, Line{196, 177, 126, 255};

/// The critter's menu icon without its empty border: 1.3 times the size the whole icon had in a
/// 101 px box, less when that does not fit w x h. Centred.
bool Pic(Art& art, int kind, int uid, int w, int h, Image& out) {
    const auto* c = art.Cat().FindCritter(kind, static_cast<uint16_t>(uid));
    const auto* it = c ? art.Cat().FindItem(c->item) : nullptr;
    if (!it || it->menu_icon.empty())
        return false;
    const Image src = art.ModelIcon(it->menu_icon);
    if (src.Empty())
        return false;
    const Image box = draw::CropAlpha(src);
    if (box.Empty())
        return false;
    const double k = std::min({131.0 / src.w, double(w) / box.w, double(h) / box.h});
    out = Image(w, h);
    draw::PasteC(out,
                 draw::ResizeArea(box, std::max(1, static_cast<int>(std::lround(box.w * k))),
                                  std::max(1, static_cast<int>(std::lround(box.h * k)))),
                 w / 2.0, h / 2.0);
    return true;
}

void Hours(uint32_t mask, int w, int h, Image& out) {
    const double cap = 12, step = (w - 2 * cap) / 24;
    out = Image(w, h);
    draw::FillRoundRect(out, 0, 0, w, h, h / 2.0, {176, 154, 100, 255});
    draw::FillRoundRect(out, 2, 2, w - 2, h - 2, h / 2.0 - 2, {240, 230, 196, 255});
    for (int t = 1; t < 8; ++t) // a tick every three hours
        draw::FillRect(out, cap + t * 3 * step - 1, 8, cap + t * 3 * step + 1, h - 8, Line);
    for (int a = 0; a < 24;) {
        if (!((mask >> a) & 1)) {
            ++a;
            continue;
        }
        int b = a;
        while (b < 24 && ((mask >> b) & 1))
            ++b;
        // a run that starts or ends at midnight fills the round end of the track
        const double x0 = a == 0 ? 4 : cap + a * step, x1 = b == 24 ? w - 4 : cap + b * step;
        draw::FillRoundRect(out, x0, 4, x1, h - 4, (h - 8) / 2.0, {111, 174, 72, 255});
        a = b;
    }
}
} // namespace

bool BuildCritterArt(Art& art, const ArtKey& key, const std::string& piece, Image& out) {
    const auto num = [&](size_t i) {
        return i < key.parts.size() ? std::atoi(std::string{key.parts[i]}.c_str()) : -1;
    };
    const int w = key.Int("w", 142), h = key.Int("h", 112);
    if (piece == "pic")
        return Pic(art, num(3), num(4), w, h, out);
    if (piece == "hours") {
        Hours(static_cast<uint32_t>(std::strtoul(key.Str("m", "0").c_str(), nullptr, 16)), w, h, out);
        return true;
    }
    if (piece == "rule") {
        out = Image(w, h);
        draw::FillRect(out, 0, 0, w, 1, Line);
        draw::FillRect(out, 0, h - 1, w, h, Line);
        draw::FillRect(out, 0, 1, 1, h - 1, Line);
        draw::FillRect(out, w - 1, 1, w, h - 1, Line);
        return true;
    }
    if (piece == "sheet") {
        out = Image(w, h);
        draw::FillRoundRect(out, 0, 0, w, h, 8, {168, 145, 90, 255});
        draw::FillRoundRect(out, 3, 3, w - 3, h - 3, 5, {250, 241, 209, 255});
        return true;
    }
    if (piece == "sel") {
        out = Image(w, h);
        draw::FillRoundRect(out, 1, 1, w - 1, h - 1, 14, Ink);
        draw::FillRoundRect(out, 5, 5, w - 5, h - 5, 10, {255, 246, 178, 255});
        return true;
    }
    if (piece == "plate") {
        const int cw = std::max(w, key.Int("cw", w));
        const double x = (cw - w) / 2.0;
        out = Image(cw, h);
        draw::FillRoundRect(out, x, 4, x + w, h, (h - 4) / 2.0, {65, 50, 34, 48});
        draw::FillRoundRect(out, x, 0, x + w, h - 4, (h - 4) / 2.0, Paper);
        return true;
    }
    if (piece == "ring") { // the capsule minus its inside
        const Rgba c = key.Col("c", Ink);
        Image in(w, h);
        out = Image(w, h);
        draw::FillRoundRect(out, 0, 0, w, h, h / 2.0, c);
        draw::FillRoundRect(in, 4, 4, w - 4, h - 4, h / 2.0 - 4, c);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                out.At(x, y)[3] = static_cast<uint8_t>(out.At(x, y)[3] * (255 - in.At(x, y)[3]) / 255);
        return true;
    }
    if (piece == "now") {
        out = Image(w, h);
        draw::FillRoundRect(out, 0, 0, w, h, w / 2.0, Paper);
        draw::FillRoundRect(out, 2, 2, w - 2, h - 2, w / 2.0 - 2, {214, 64, 52, 255});
        return true;
    }
    return false;
}

} // namespace acnh
