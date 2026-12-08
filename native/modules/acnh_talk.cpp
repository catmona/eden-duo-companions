// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_talk.h"

#include <algorithm>

namespace acnh {

int PickTalkPartner(const TalkCand* c, size_t n, std::string_view keep, float reach) {
    int spk = -1, kept = -1, near = -1;
    for (size_t i = 0; i < n; ++i) {
        if (!c[i].talky || c[i].d >= reach)
            continue;
        const int k = static_cast<int>(i);
        if (c[i].speaking && (spk < 0 || c[i].d < c[spk].d))
            spk = k;
        if (!keep.empty() && c[i].label == keep)
            kept = k;
        if (near < 0 || c[i].d < c[near].d)
            near = k;
    }
    return spk >= 0 ? spk : kept >= 0 ? kept : near;
}

bool TalkSession::IsHost(std::string_view l) {
    // Blathers, Orville, Wilbur, Tom Nook, Isabelle, Brewster, Sable, Luna, Kapp'n, Harvey, Cyrus and
    // Reese, Celeste, K.K. on his stool. Not the shopkeepers: Timmy, Tommy and Mabel go to cReaction
    // for the whole talk (LIVE Dec 1 and 2), and so does every villager seen.
    static constexpr std::string_view hosts[] = {"owl", "dod", "doc", "rco", "sza", "pge", "hgs",
                                                 "tap", "kpp", "spn", "alp", "alw", "ows"};
    return l.starts_with("tkk") || std::find(std::begin(hosts), std::end(hosts), l) != std::end(hosts);
}

void TalkSession::Begin(std::string_view label, Phase p, uint64_t now) {
    if (phase == Phase::None || label != who) { // a tapped card whose NPC is now talked to stays up
        who = label;
        ++rises;
        dismissed = false;
        to_rise = talk_ms ? static_cast<uint32_t>(now - talk_ms) : 0;
    }
    phase = p;
    over_ms = other_ms = 0;
}

void TalkSession::Tap(std::string_view label, uint64_t now) {
    if (phase == Phase::Talk && label != who)
        return; // a talk is about its speaker
    by_host = false;
    if (phase != Phase::Talk)
        phase = Phase::None, Begin(label, Phase::Tap, now);
    dismissed = false;
    tap_ms = now;
}

void TalkSession::Dismiss() {
    if (phase == Phase::Talk)
        dismissed = true;
    else
        phase = Phase::None;
}

void TalkSession::Step(const TalkSample& s) {
    const bool talking = !s.away && s.player.find("Talk") != std::string_view::npos;
    if (!talking)
        talk_ms = near_ms = other_ms = 0;
    else if (!talk_ms)
        talk_ms = s.now ? s.now : 1;

    if (phase == Phase::Talk) {
        if (!s.free && !s.away)
            over_ms = 0;
        else if (!over_ms)
            over_ms = s.now ? s.now : 1;
        if (over_ms && s.now - over_ms >= OverMs)
            phase = Phase::None, over_ms = 0;
    } else if (phase == Phase::Tap && (s.away || s.now - tap_ms >= TapMs)) {
        phase = Phase::None;
    }
    if (!talking)
        return;

    if (phase != Phase::Talk) {
        if (!s.talker.empty()) {
            by_host = false;
            Begin(s.talker, Phase::Talk, s.now);
            return;
        }
        if (!IsHost(s.near)) {
            near_ms = 0;
        } else if (!near_ms || near_who != s.near) {
            near_who = s.near;
            near_ms = s.now;
        } else if (s.now - near_ms >= HostMs) {
            by_host = true;
            Begin(s.near, Phase::Talk, s.now);
        }
        return;
    }
    // the talk goes on with someone else (Isabelle hands over to Tom Nook): its first partner has left
    // its talk state and another NPC has been in one for a while. A host's session keeps its host.
    if (by_host || s.talker.empty() || s.talker == who) {
        other_ms = 0;
    } else if (!other_ms || other != s.talker) {
        other = s.talker;
        other_ms = s.now;
    } else if (s.now - other_ms >= OtherMs) {
        Begin(s.talker, Phase::Talk, s.now);
    }
}

} // namespace acnh
