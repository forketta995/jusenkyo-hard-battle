#pragma once

#include "hard_battle_versus_session.h"
#include "hard_battle_replay_video.h"

#include <cstdlib>

namespace hard_battle_local_match {

using namespace hard_battle_versus;

inline bool advance_port(Replay &replay, unsigned port, unsigned frames, uint16_t button) {
    return replay.advance(frames, port == 0 ? button : 0, port == 1 ? button : 0);
}

inline bool verify_pause(Replay &replay, unsigned port) {
    constexpr uint16_t paused = 0x6D0E;
    const auto first_health = word(replay.cpu, player_health);
    const auto second_health = word(replay.cpu, opponent_health);
    if (!advance_port(replay, port, 2, JOYPAD_START) || !replay.advance(60) ||
        scene(replay.cpu) != paused || word(replay.cpu, player_health) != first_health ||
        word(replay.cpu, opponent_health) != second_health ||
        !advance_port(replay, port, 2, JOYPAD_START) || !replay.advance(10) ||
        scene(replay.cpu) != fight) {
        replay.report("pause-stop");
        return false;
    }
    replay.report(port == 0 ? "player-one-pause" : "player-two-pause");
    return true;
}

inline bool verify_independent_players(Replay &replay) {
    auto &cpu = replay.cpu;
    if (!replay.advance(60)) {
        return false;
    }
    SnesFrame frame;
    if (!snes_render_mode1(cpu.ppu, frame) || !both_health_bars_visible(frame)) {
        replay.report("hud-stop");
        return false;
    }
    for (unsigned port = 0; port < 2; ++port) {
        const auto address = port == 0 ? player_position : second_position;
        const auto other_address = port == 0 ? second_position : player_position;
        const auto own = word(cpu, address);
        const auto other = word(cpu, other_address);
        const auto other_state = word(cpu, state_addresses[1 - port]);
        const auto direction = own < other ? JOYPAD_LEFT : JOYPAD_RIGHT;
        const auto distance = std::abs(static_cast<int>(own) - other);
        if (!advance_port(replay, port, 12, direction) ||
            std::abs(static_cast<int>(word(cpu, address)) - word(cpu, other_address)) <= distance ||
            word(cpu, state_addresses[1 - port]) != other_state ||
            !replay.advance(6)) {
            replay.report(port == 0 ? "player-one-movement-stop" : "player-two-movement-stop");
            return false;
        }
    }
    for (unsigned port = 0; port < 2; ++port) {
        const auto idle = word(cpu, state_addresses[port]);
        if (!advance_port(replay, port, 1, JOYPAD_Y)) {
            return false;
        }
        bool attacked = false;
        for (unsigned tick = 0; tick < 60; ++tick) {
            attacked |= word(cpu, state_addresses[port]) != idle;
            if (!replay.advance(1)) {
                return false;
            }
        }
        if (!attacked) {
            replay.report(port == 0 ? "player-one-attack-stop" : "player-two-attack-stop");
            return false;
        }
        replay.report(port == 0 ? "player-one-input" : "player-two-input");
    }
    return true;
}

inline bool finish_round(Replay &replay, unsigned winner, bool natural) {
    auto &cpu = replay.cpu;
    const unsigned loser_health = winner == 0 ? opponent_health : player_health;
    const unsigned winner_position = winner == 0 ? player_position : second_position;
    const unsigned loser_position = winner == 0 ? second_position : player_position;
    if (natural) {
        for (unsigned attempt = 0; attempt < 800 && word(cpu, loser_health) != 0; ++attempt) {
            const int distance = static_cast<int>(word(cpu, loser_position)) - word(cpu, winner_position);
            if (std::abs(distance) > 36) {
                if (!advance_port(replay, winner, 8, distance > 0 ? JOYPAD_RIGHT : JOYPAD_LEFT)) {
                    return false;
                }
                const int next_distance = static_cast<int>(word(cpu, loser_position)) - word(cpu, winner_position);
                if (std::abs(next_distance) < std::abs(distance)) {
                    continue;
                }
            }
            const auto attack = attempt % 3 == 0 ? JOYPAD_Y : JOYPAD_B;
            if (!advance_port(replay, winner, 1, attack) || !replay.advance(12)) {
                return false;
            }
            if (scene(cpu) != fight) {
                break;
            }
        }
    } else {
        // Force the result only in this test, then execute the cartridge's
        // ordinary round transition.
        cpu.work_ram[loser_health] = cpu.work_ram[loser_health + 1] = 0;
    }
    if (word(cpu, loser_health) != 0) {
        return false;
    }
    ++replay.rounds_won;
    replay.report(winner == 0 ? "player-one-round" : "player-two-round");
    return wait_until(replay, 600, [](const auto &state) { return scene(state) != fight; });
}

} // namespace hard_battle_local_match
