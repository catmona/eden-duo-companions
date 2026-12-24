// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// WHY: within one dialogue the player may give things, open the pockets or a shop, play an emotion (cEmotionEffectAction for 3 s) and the NPC may leave its talk state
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
    std::string_view scene;   ///< the stage name ("" not read)
    uint64_t now = 0;         ///< steady ms
};

class TalkSession {
public:
    static constexpr uint64_t OverMs = 100;  ///< control this long = over (6 samples; nobody talks again sooner)
    static constexpr uint64_t HostMs = 120;  ///< a host without a talk state of its own is certain after this
    static constexpr uint64_t OtherMs = 500; ///< another talker this long, while the talk goes on = a new talk

    enum class Phase : uint8_t { None, Talk, Tap };

    void Step(const TalkSample& s);
    /// A Today chip: the card of `label` (an NPC, or an event without one). It stays until Dismiss, a scene
    /// change, loading or a talk in the world.
    void Tap(std::string_view label, uint64_t now);
    /// A tab or backdrop tap.
    void Dismiss();
    /// After the event list is built: a chip's card ends when its event is no longer listed.
    void Keep(bool listed);

    bool Shown() const { return phase != Phase::None && !dismissed; }
    /// An NPC behind a counter, on a stage or at a desk: it may stay in its waiting state for the whole
    /// talk, so being the nearest one is enough. Anyone else has to be in a talk state itself, which is
    /// what keeps door prompts and passers-by out.
    static bool IsHost(std::string_view label);
    static bool Talks(std::string_view player) { return player.find("Talk") != std::string_view::npos; }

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
    uint64_t near_ms = 0, other_ms = 0;
    std::string near_who, other, scene;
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

}
