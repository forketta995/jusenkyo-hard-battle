#pragma once

#include "hard_battle_replay_session.h"

#include <iterator>

namespace hard_battle_versus {

using namespace hard_battle_replay;

constexpr unsigned second_selection = 0x0A96;
constexpr uint16_t select_scene = 0x79FE;
constexpr uint16_t arena_scene = 0x7101;
constexpr unsigned arena_cursor = 0x00EC;
constexpr unsigned arena_id = 0x0072;
constexpr unsigned player_position = 0x072E;
constexpr unsigned second_position = 0x0730;
constexpr unsigned state_addresses[] = {0x0D20, 0x0D22};
constexpr unsigned arenas[] = {0, 1, 2, 3, 4, 6, 7, 8, 10, 11, 12, 13, 14};

template <typename Predicate>
bool wait_until(Replay &replay, unsigned limit, Predicate ready) {
    for (unsigned frame = 0; frame < limit; ++frame) {
        if (ready(replay.cpu)) {
            return true;
        }
        if (!replay.advance(1)) {
            return false;
        }
    }
    return ready(replay.cpu);
}

inline bool round_ready(const Cpu65816 &cpu) {
    return scene(cpu) == fight && word(cpu, player_health) == full_health &&
           word(cpu, opponent_health) == full_health;
}

inline bool enter_local_mode(Replay &replay, unsigned menu_index) {
    if (!replay.advance(180) || !replay.tap(JOYPAD_START, 35) ||
        scene(replay.cpu) != menu) {
        return false;
    }
    for (unsigned index = 1; index <= menu_index; ++index) {
        if (!replay.tap(JOYPAD_RIGHT, 12) || word(replay.cpu, 0xF2) != index) {
            return false;
        }
    }
    replay.report("local-mode-menu");
    if (!replay.tap(JOYPAD_START, 1)) {
        return false;
    }
    return wait_until(replay, 300, [](const auto &cpu) { return scene(cpu) == select_scene; }) &&
           replay.advance(35);
}

inline bool enter_versus(Replay &replay) {
    return enter_local_mode(replay, 1);
}

inline bool select_portrait(Replay &replay, unsigned port, unsigned target,
                            unsigned roster_size = std::size(character_ids)) {
    const unsigned address = port == 0 ? selection : second_selection;
    const unsigned other_address = port == 0 ? second_selection : selection;
    const auto other = replay.cpu.work_ram[other_address];
    for (unsigned step = 0; step < roster_size; ++step) {
        const auto cursor = replay.cpu.work_ram[address];
        if (cursor == target) {
            return true;
        }
        const auto direction = cursor < target ? JOYPAD_RIGHT : JOYPAD_LEFT;
        if (!replay.tap_ports(port == 0 ? direction : 0, port == 1 ? direction : 0, 8) ||
            replay.cpu.work_ram[address] == cursor ||
            replay.cpu.work_ram[other_address] != other) {
            return false;
        }
    }
    return false;
}

inline bool choose_arena(Replay &replay, unsigned target) {
    constexpr unsigned columns = 5;
    constexpr unsigned rows = 3;
    if (!wait_until(replay, 600, [](const auto &cpu) { return scene(cpu) == arena_scene; }) ||
        !replay.advance(30)) {
        return false;
    }
    for (unsigned attempt = 0; attempt < columns * rows; ++attempt) {
        const auto cursor = word(replay.cpu, arena_cursor);
        if (cursor == target) {
            std::cout << "arena-selected cursor=" << cursor
                      << " stage=" << static_cast<unsigned>(replay.cpu.work_ram[arena_id]) << '\n';
            return replay.tap(JOYPAD_START, 1);
        }
        // The middle row has gaps at each edge; leave it before selecting an
        // edge column. The cartridge skips unavailable entries itself.
        const bool middle_edge = cursor / columns == 1 &&
            (target % columns == 0 || target % columns == columns - 1);
        const uint16_t direction = cursor % columns == target % columns || middle_edge ?
            JOYPAD_DOWN : JOYPAD_RIGHT;
        const bool second_port = attempt % 2 != 0;
        if (!replay.tap_ports(second_port ? 0 : direction, second_port ? direction : 0, 8) ||
            word(replay.cpu, arena_cursor) == cursor) {
            return false;
        }
    }
    return false;
}

inline bool select_fighters(Replay &replay, unsigned second, unsigned arena) {
    if (!select_portrait(replay, 0, replay.character) ||
        !select_portrait(replay, 1, second)) {
        return false;
    }
    replay.report("portraits-selected");
    if (!replay.tap_ports(JOYPAD_START, JOYPAD_START, 1) || !choose_arena(replay, arena)) {
        return false;
    }
    return wait_until(replay, 1200, round_ready) &&
           fighter_id(replay.cpu, player_id) == character_ids[replay.character] &&
           fighter_id(replay.cpu, opponent_id) == character_ids[second];
}

} // namespace hard_battle_versus
