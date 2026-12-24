#include "hard_battle_replay_session.h"
#include "hard_battle_rom.h"
#include "hard_battle_replay_video.h"
#include "snes_frame.h"

#include <memory>
#include <algorithm>
#include <charconv>
#include <iostream>
#include <string_view>

namespace {

using namespace hard_battle_replay;

bool run_story(Replay &replay, bool exercise_combat, bool full_scenes) {
    auto &cpu = replay.cpu;
    unsigned playing_frames = 0;
    unsigned credits_frames = 0;
    unsigned closing_frames = 0;
    unsigned nonfight_frames = 0;
    unsigned previous_opponent = 0xFFFF;
    uint16_t starting_position = 0;
    bool player_moved = false;
    bool health_bars_visible = false;
    bool round_active = false;
    bool title_visible = false;
    SnesFrame frame;
    for (unsigned tick = 0; tick < 80000; ++tick) {
        const auto callback = scene(cpu);
        const bool fighting = callback == fight;
        nonfight_frames = fighting ? 0 : nonfight_frames + 1;
        credits_frames += callback == credits;
        closing_frames += callback == closing_card;
        if (credits_frames >= 9000 && callback == title && cpu.ppu.visible_display == 15 && !title_visible) {
            title_visible = snes_render_mode1(cpu.ppu, frame) &&
                            std::ranges::any_of(frame.pixels, [](uint32_t pixel) { return pixel != 0; });
        }
        if (title_visible && callback == menu) {
            return replay.matches_started == 10 && replay.rounds_won == 20;
        }
        if (!fighting) {
            round_active = false;
        }
        uint16_t buttons = 0;
        if (fighting && !round_active && word(cpu, player_health) == full_health &&
            word(cpu, opponent_health) == full_health) {
            round_active = true;
            playing_frames = 0;
            starting_position = word(cpu, 0x072E);
            player_moved = false;
            health_bars_visible = false;
            const auto opponent = fighter_id(cpu, opponent_id);
            if (opponent != previous_opponent) {
                ++replay.matches_started;
                previous_opponent = opponent;
                replay.report("match");
            }
        }
        if (fighting && round_active) {
            const unsigned practice_frames = exercise_combat ? 75 : 0;
            player_moved |= word(cpu, 0x072E) != starting_position;
            if (exercise_combat && !health_bars_visible && playing_frames % 10 == 0 &&
                snes_render_mode1(cpu.ppu, frame)) {
                health_bars_visible = both_health_bars_visible(frame);
            }
            if (playing_frames == practice_frames) {
                if (exercise_combat && (!player_moved || !health_bars_visible || word(cpu, player_health) == 0 ||
                    !snes_render_mode1(cpu.ppu, frame) ||
                    std::ranges::all_of(frame.pixels, [&frame](uint32_t pixel) {
                        return pixel == frame.pixels.front();
                    }))) {
                    replay.report("combat-probe-stop");
                    return false;
                }
                // Force the result in the replay only, then let the guest finish the round.
                cpu.work_ram[opponent_health] = cpu.work_ram[opponent_health + 1] = 0;
                ++replay.rounds_won;
                ++playing_frames;
            } else if (playing_frames < practice_frames) {
                buttons = playing_frames < 25 ? JOYPAD_RIGHT :
                          playing_frames == 27 ? JOYPAD_Y :
                          playing_frames == 45 ? JOYPAD_B : 0;
                ++playing_frames;
            }
        } else if (!fighting && ((credits_frames == 0 && callback != title &&
                                 (!full_scenes || nonfight_frames >= 6000)) ||
                                (callback == credits && credits_frames >= 9000) ||
                                (callback == closing_card && closing_frames >= 120) ||
                                (callback == title && title_visible))) {
            buttons = tick % 48 == 0 ? JOYPAD_START : 0;
        }
        if (!replay.advance(1, buttons)) {
            return false;
        }
    }
    return false;
}

} // namespace

int main(int argc, char **argv) {
    if (argc < 3 || argc > 5) {
        return 2;
    }
    bool route_only = false;
    bool full_scenes = false;
    for (int argument = 3; argument < argc; ++argument) {
        const std::string_view flag = argv[argument];
        if (flag == "--route-only") {
            route_only = true;
        } else if (flag == "--full-scenes") {
            full_scenes = true;
        } else {
            return 2;
        }
    }
    const std::string_view cursor = argv[2];
    const auto storage = std::make_unique<Replay>();
    auto &replay = *storage;
    const auto parsed = std::from_chars(cursor.data(), cursor.data() + cursor.size(), replay.character);
    if (parsed.ec != std::errc{} || parsed.ptr != cursor.data() + cursor.size() || replay.character >= 10) {
        return 2;
    }
    const auto rom = load_hard_battle_rom(argv[1]);
    if (rom.empty()) {
        return 2;
    }
    if (!replay.boot(rom) || !select_character(replay, full_scenes)) {
        replay.report("opening-stop");
        return 1;
    }
    const bool complete = run_story(replay, !route_only, full_scenes) &&
                          fighter_id(replay.cpu, player_id) == character_ids[replay.character];
    replay.report(complete ? "complete" : "story-stop");
    return complete ? 0 : 1;
}
