#pragma once

#include "hard_battle_versus_session.h"

#include <array>

namespace hard_battle_team {

using namespace hard_battle_versus;

constexpr unsigned team_size = 5;
constexpr unsigned roster_size = 12;
constexpr unsigned team_pick_table = 0x141E;
constexpr unsigned team_pick_counts = 0x1428;
constexpr unsigned team_character_ids[] = {0, 1, 9, 6, 4, 3, 5, 2, 8, 7, 10, 11};
using Team = std::array<unsigned, team_size>;

inline bool pick_pair(Replay &replay, const Team &first, const Team &second, unsigned index) {
    if (!select_portrait(replay, 0, first[index], roster_size) ||
        !select_portrait(replay, 1, second[index], roster_size) ||
        !replay.tap_ports(JOYPAD_START, JOYPAD_START, 20)) {
        return false;
    }
    const auto count = index + 1;
    const auto expected = first[index] | (second[index] << 8);
    if (word(replay.cpu, team_pick_counts) != (count | (count << 8)) ||
        word(replay.cpu, team_pick_table + index * 2) != expected) {
        replay.report("team-pick-stop");
        return false;
    }
    std::cout << "team-pick index=" << index << " first=" << first[index]
              << " second=" << second[index] << '\n';
    return true;
}

inline bool select_teams(Replay &replay, const Team &first, const Team &second, bool cancel) {
    if (!enter_local_mode(replay, 2)) {
        return false;
    }
    if (cancel) {
        // A simultaneous request for the same portrait is resolved by the
        // cartridge's selection logic. Both accepted picks must be distinct.
        if (!select_portrait(replay, 0, first[0], roster_size) ||
            !select_portrait(replay, 1, first[0], roster_size) ||
            !replay.tap_ports(JOYPAD_START, JOYPAD_START, 20) ||
            word(replay.cpu, team_pick_counts) != 0x0101 ||
            replay.cpu.work_ram[team_pick_table] == replay.cpu.work_ram[team_pick_table + 1] ||
            !replay.tap_ports(JOYPAD_B, JOYPAD_B, 20) ||
            word(replay.cpu, team_pick_counts) != 0) {
            replay.report("team-cancel-stop");
            return false;
        }
        replay.report("team-cancel");
    }
    for (unsigned index = 0; index < team_size; ++index) {
        if (!pick_pair(replay, first, second, index)) {
            return false;
        }
    }
    replay.report("teams-selected");
    return replay.tap_ports(JOYPAD_START, JOYPAD_START, 1);
}

} // namespace hard_battle_team
