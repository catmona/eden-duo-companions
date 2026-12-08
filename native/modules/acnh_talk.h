// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The talk session: who the companion's one card is about, from the first moment a partner is
// certain until the player has control again. Pure (no game reads, no clock of its own), so the PC
// replays recorded talks through it (build-v3/talktest).
//
//   NONE --player in a talk state and a partner is certain--> TALK   (one rise)
//   NONE --Tap() (a Today chip)------------------------------> TAP    (one rise, TapMs)
//   TAP  --the player talks to the same one------------------> TALK   (no new rise)
//   TAP  --anyone else is certain----------------------------> TALK   (one rise)
//   TALK --the player is free, or the scene / phone is up, for OverMs--> NONE
//
// Between the first and the last state of one dialogue the player also gives things, opens the
// pockets or a shop, plays an emotion (cEmotionEffectAction for 3 s in the middle of a talk, LIVE
// Dec 2) and the NPC may leave its own talk state: none of that ends a session. Dismiss() hides the
// card for the rest of its session.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace acnh {

struct TalkSample {
    std::string_view player;  ///< the player's state name, empty = not read
    bool free = false;        ///< the player has control: walks or stands under the normal camera
    bool away = false;        ///< loading, title, online or the NookPhone: never part of a talk
    std::string_view talker;  ///< the nearest NPC in a talk state of its own ("" none)
    std::string_view near;    ///< the nearest visible NPC in reach ("" none)
    uint64_t now = 0;         ///< steady ms
};

class TalkSession {
public:
    static constexpr uint64_t OverMs = 100;  ///< control this long = over (6 samples; nobody talks again sooner)
    static constexpr uint64_t HostMs = 120;  ///< a host without a talk state of its own is certain after this
    static constexpr uint64_t OtherMs = 500; ///< another talker this long, while the talk goes on = a new talk
    static constexpr uint64_t TapMs = 8000;  ///< a chip's card

    enum class Phase : uint8_t { None, Talk, Tap };

    void Step(const TalkSample& s);
    /// A Today chip: the card of `label` (an NPC, or an event without one).
    void Tap(std::string_view label, uint64_t now);
    /// A tab or backdrop tap.
    void Dismiss();

    bool Shown() const { return phase != Phase::None && !dismissed; }
    /// An NPC behind a counter, on a stage or at a desk: it may stay in its waiting state for the whole
    /// talk, so being the nearest one is enough. Anyone else has to be in a talk state itself, which is
    /// what keeps door prompts and passers-by out.
    static bool IsHost(std::string_view label);

    Phase phase = Phase::None;
    std::string who;        ///< the session's partner; kept after the end, for the card's way out
    uint32_t rises = 0;     ///< sessions so far (one rise each)
    bool dismissed = false;
    bool by_host = false;   ///< named by IsHost, not by its own talk state
    uint32_t to_rise = 0;   ///< ms from the first talk sample to this session's rise

private:
    void Begin(std::string_view label, Phase p, uint64_t now);

    uint64_t talk_ms = 0;   ///< the player's talk states began (0 = not in one)
    uint64_t over_ms = 0;   ///< control / away began
    uint64_t tap_ms = 0;
    uint64_t near_ms = 0, other_ms = 0;
    std::string near_who, other;
};

/// One NPC in reach of the talking player, as the actor-list walk sees it.
struct TalkCand {
    std::string_view label;
    float d = 0;             ///< distance to the player
    bool talky = false;      ///< in a talk state of its own (cReaction, *Talk*, *Conversation*)
    bool speaking = false;   ///< the talk state of the one whose line is on screen (cReaction)
};

/// Which of a group's partners the card is about. The one whose line is up (`speaking`, nearest if
/// several) wins; with no speaker marked, the previous partner `keep` while it is still in a talk state
/// (the card does not jump on a pause between lines); else the nearest talky one. -1 = nobody.
int PickTalkPartner(const TalkCand* c, size_t n, std::string_view keep, float reach = 60.f);

} // namespace acnh
