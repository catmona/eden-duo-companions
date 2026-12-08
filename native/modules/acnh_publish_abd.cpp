// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The ABD moment (mocks/p3/abd.png): while the player is inside Resident Services (SceneStructure 20, where the ABD
// and the Nook Stop stand; nothing tells the machine apart from the building) the bottom screen shows the savings,
// the wallet, the next interest day and the Nook Miles. Its values:
//   abd.on                     1 inside Resident Services and not sent away with the Island button
//   abd.save, abd.save.on      "12,345 Bells" (savings, "" when not read)
//   abd.wallet, abd.wallet.on  the pockets wallet
//   abd.next, abd.days         "on Jan. 1", "in 25 days" (interest is paid on the 1st; the rate is not shown)
//   abd.when                   "on Jan. 1, in 25 days" (the two above as the Interest row's one line)
//   abd.int, abd.int.on        "about 42 Bells": the next payment, 0.05% of the savings as read now (the game's own
//                              rule for the balance it counts is not read, hence "about"); "" with abd.next
//   abd.cap                    "Next payment in 25 days, on your savings" (the Interest card's caption)
//   abd.put.on                 always 0: no read gives this month's deposits (gap)
//   abd.miles, abd.worth       "12,450 Miles", "worth 72,000 Bells as Bell vouchers" (500 Miles a voucher)
#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <string>

#include "acnh_catalog.h"
#include "acnh_lang.h"

#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

namespace acnh {

using namespace pub;

namespace {

// Diagnostics only: `adb shell setprop debug.acnh.abd 1` acts as if the player stood in Resident Services.
bool ForcedAbd() {
#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
    char b[PROP_VALUE_MAX] = {};
    return __system_property_get("debug.acnh.abd", b) > 0 && b[0] == '1';
#else
    return false;
#endif
}

int MonthDays(int y, int m) {
    static const int d[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    return m == 2 && leap ? 29 : d[(m - 1) % 12];
}

} // namespace

// The cpedia moment (mocks/p3/cpedia.png, page "cpedia"): opens while the game's own Critterpedia app runs on the
// NookPhone (phone cExecContent with the cursor's app labelled MenuDevice "0005"; probe1 2026-12-07,
// signals-RESEARCH.md), on the kind the Critterpedia page shows. The diagnostics prop still forces a kind:
// `adb shell setprop debug.acnh.cpedia 2` (1 insects, 2 fish, 3 sea creatures). Returns the kind + 1, or 0.
int Publisher::CpediaKind(const live::LiveSnapshot& s) {
    int v = 0;
#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
    char b[PROP_VALUE_MAX] = {};
    if (__system_property_get("debug.acnh.cpedia", b) > 0)
        v = b[0] >= '1' && b[0] <= '3' && !b[1] ? b[0] - '0' : 0;
#endif
    int app = -1; // the app under the home grid's cursor
    if (s.phone_ui.ok && s.phone_ui.cursor >= 0 && s.phone_ui.cursor < static_cast<int>(s.phone_ui.ids.size()))
        app = s.phone_ui.ids[static_cast<size_t>(s.phone_ui.cursor)];
    if (!s.phone_open)
        phone_app_last = -1;
    else if (s.phone.name != "cExecContent" && app >= 0)
        phone_app_last = app; // remembered from the home grid, in case the grid is gone inside the app
    if (!v && s.phone_open && s.phone.name == "cExecContent") {
        const int a = app >= 0 ? app : phone_app_last;
        for (const auto& d : s.app_defs)
            if (a >= 0 && d.id == a && d.label == "0005")
                v = crit_kind >= 0 && crit_kind <= 2 ? crit_kind + 1 : 1;
    }
    if (!v)
        cpedia_dismissed = false;
    return cpedia_dismissed || lang < 0 ? 0 : v;
}

void Publisher::BuildAbd(const live::LiveSnapshot& s) {
    const bool inside = ForcedAbd() || live::SceneStructure(s.stage_name) == 20;
    if (!inside)
        abd_dismissed = false; // a new visit opens it again
    abd_in = inside;
    o_abd.Clear();
    const bool on = inside && !abd_dismissed && lang >= 0;
    o_abd.I("abd.on", on ? 1 : 0);
    const bool de = lang == static_cast<int>(Lang::EUde);
    const bool save = on && s.bank >= 0, wal = on && s.wallet >= 0, mil = on && s.miles >= 0;
    o_abd.I("abd.save.on", save ? 1 : 0);
    // the bag before the number says Bells: the number stands alone (v5 progress)
    o_abd.T("abd.save", save ? Num(s.bank) : "");
    o_abd.I("abd.total.on", save && wal ? 1 : 0);
    o_abd.T("abd.total", save && wal ? Num(s.bank + s.wallet) : "");
    o_abd.I("abd.wallet.on", wal ? 1 : 0);
    o_abd.T("abd.wallet", wal ? Num(s.wallet) : "");
    const bool next = on && s.clock_ok && s.mo >= 1 && s.mo <= 12 && s.d >= 1;
    o_abd.I("abd.next.on", next ? 1 : 0);
    if (next) {
        static const char* en[12] = {"Jan.", "Feb.", "Mar.", "Apr.", "May", "June",
                                     "July", "Aug.", "Sept.", "Oct.", "Nov.", "Dec."};
        static const char* dm[12] = {"Januar", "Februar", "M\xC3\xA4rz", "April", "Mai", "Juni",
                                     "Juli", "August", "September", "Oktober", "November", "Dezember"};
        const int nm = s.mo % 12; // the next month, 0-based
        const int days = MonthDays(s.y, s.mo) - s.d + 1;
        o_abd.T("abd.next", de ? std::string{"am 1. "} + dm[nm] : std::string{"on "} + en[nm] + " 1");
        const std::string in = de ? (days == 1 ? std::string{"morgen"} : "in " + std::to_string(days) + " Tagen")
                                  : (days == 1 ? std::string{"tomorrow"} : "in " + std::to_string(days) + " days");
        o_abd.T("abd.days", in);
        o_abd.T("abd.when", (de ? std::string{"am 1. "} + dm[nm] : std::string{"on "} + en[nm] + " 1") + ", " + in);
        // visits13: the card sits under the savings, so the caption does not say "savings" again
        o_abd.T("abd.cap", de ? "N\xC3\xA4" "chste Zahlung " + in : "Next payment " + in);
    } else {
        o_abd.T("abd.next", "");
        o_abd.T("abd.days", "");
        o_abd.T("abd.when", "");
        o_abd.T("abd.cap", "");
    }
    const bool intr = save && next;
    o_abd.I("abd.int.on", intr ? 1 : 0);
    o_abd.T("abd.int", intr ? (de ? "etwa " + Num(s.bank / 2000) + " Sternis" : "about " + Num(s.bank / 2000) + " Bells")
                            : "");
    o_abd.I("abd.put.on", 0);
    o_abd.I("abd.miles.on", mil ? 1 : 0);
    o_abd.T("abd.miles", mil ? Num(s.miles) + (de ? " Meilen" : " Miles") : "");
    // a Bell voucher (500 Miles at the Nook Stop) sells for a quarter of its ItemParam price
    if (abd_voucher < 0 && services.catalog) {
        abd_voucher = 0;
        for (const auto& it : services.catalog->Items())
            if (it.price > 0 && services.catalog->ItemName(Lang::USen, it.id) == "Bell voucher") {
                abd_voucher = it.price / 4;
                break;
            }
    }
    const int64_t worth = mil && abd_voucher > 0 ? (s.miles / 500) * abd_voucher : 0;
    o_abd.I("abd.worth.on", worth > 0 ? 1 : 0);
    // v5 progress: the Miles tile (the number, the Miles to the next voucher) and the voucher tile (their worth)
    o_abd.T("abd.miles.n", mil ? Num(s.miles) : "");
    const int64_t more = mil ? 500 - s.miles % 500 : 0;
    o_abd.T("abd.miles.sub", !mil ? "" : de ? "noch " + Num(more) + " bis zum n\xC3\xA4" "chsten Gutschein"
                                              : Num(more) + " more for the next voucher");
    o_abd.T("abd.vch", worth > 0 ? Num(worth) : "");
    const int64_t nv = mil ? s.miles / 500 : 0;
    o_abd.T("abd.vch.n", worth <= 0 ? "" : de ? std::to_string(nv) + " Gutscheine an der Nook Stop"
                                               : std::to_string(nv) + (nv == 1 ? " voucher" : " vouchers") +
                                                     " at the Nook Stop");
    o_abd.T("abd.worth", worth > 0 ? (de ? "als Gutscheine " + Num(worth) + " Sternis wert"
                                         : "worth " + Num(worth) + " Bells as Bell vouchers")
                                   : "");
}

} // namespace acnh
