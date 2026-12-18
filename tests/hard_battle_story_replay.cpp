#include "hard_battle_program.h"
#include "hard_battle_rom.h"
#include "hard_battle_replay_video.h"
#include "snes_audio.h"
#include "snes_frame.h"

#include <algorithm>
#include <charconv>
#include <iostream>
#include <string_view>

namespace {

constexpr unsigned player_id = 0x0D14;
constexpr unsigned opponent_id = 0x0D16;
constexpr unsigned player_health = 0x0CC6;
constexpr unsigned opponent_health = 0x0CC8;
constexpr unsigned selection = 0x0A94;
constexpr uint16_t full_health = 0x6000;
constexpr uint16_t fight = 0x66DA;
constexpr uint16_t credits = 0xAB64;
constexpr uint16_t closing_card = 0xAC59;
constexpr uint16_t title = 0xA116;
constexpr uint16_t menu = 0xA1DB;

uint16_t word(const Cpu65816 &cpu, unsigned address) {
    return cpu.work_ram[address] | (cpu.work_ram[address + 1] << 8);
}

uint16_t scene(const Cpu65816 &cpu) {
    return word(cpu, 0x162 + cpu.work_ram[0x160]);
}

uint16_t fighter_id(const Cpu65816 &cpu, unsigned address) {
    return word(cpu, address) & 0x7FFF;
}

struct Replay {
    Cpu65816 cpu{};
    SnesAudio audio;
    unsigned matches_started = 0;
    unsigned rounds_won = 0;
    unsigned character = 0;
    BootResult result = BOOT_FRAME;

    bool advance(unsigned count, uint16_t buttons = 0) {
        cpu.joypad_input[0] = buttons;
        for (unsigned frame = 0; frame < count; ++frame) {
            result = hard_battle_preview_advance(&cpu);
            if (result != BOOT_FRAME) {
                return false;
            }
            audio.take_samples();
        }
        return true;
    }

    bool tap(uint16_t buttons, unsigned delay) {
        return advance(1, buttons) && advance(delay);
    }

    void report(std::string_view status) const {
        std::cout << status << " cursor=" << character
                  << " player=" << fighter_id(cpu, player_id)
                  << " opponent=" << fighter_id(cpu, opponent_id)
                  << " matches=" << matches_started << " rounds=" << rounds_won
                  << " frame=" << cpu.frame_count << " result=" << result
                  << " pc=0x" << std::hex << cpu.pc << " last=0x" << cpu.last_block
                  << " scene=0x" << scene(cpu) << " x=0x" << cpu.x << " y=0x" << cpu.y
                  << " stack=0x" << cpu.stack << " return=0x" << word(cpu, cpu.stack + 1)
                  << " db=0x" << static_cast<unsigned>(cpu.data_bank)
                  << " dp=0x" << cpu.direct_page << " a=0x" << cpu.accumulator
                  << " input=0x" << cpu.joypad_input[0]
                  << " player_state=0x" << word(cpu, 0x0D20)
                  << " opponent_state=0x" << word(cpu, 0x0D22)
                  << " script=0x" << word(cpu, 0x8E)
                  << " wram_progress=0x" << word(cpu, 0x1416)
                  << " bus=0x" << cpu.unmapped_address << std::dec << std::endl;
    }
};

bool select_character(Replay &replay, bool full_scenes) {
    auto &cpu = replay.cpu;
    if (!replay.advance(180) || !replay.tap(JOYPAD_START, 35) || scene(cpu) != menu ||
        !replay.tap(JOYPAD_START, 669) || !replay.tap(JOYPAD_START, 269)) {
        return false;
    }
    if (scene(cpu) != 0x79FE) {
        return false;
    }
    for (unsigned cursor = 1; cursor <= replay.character; ++cursor) {
        if (!replay.tap(JOYPAD_RIGHT, 6) || cpu.work_ram[selection] != cursor) {
            return false;
        }
    }
    return replay.tap(JOYPAD_A, 149) && (full_scenes || replay.tap(JOYPAD_START, 1));
}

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
    Replay replay;
    const auto parsed = std::from_chars(cursor.data(), cursor.data() + cursor.size(), replay.character);
    if (parsed.ec != std::errc{} || parsed.ptr != cursor.data() + cursor.size() || replay.character >= 10) {
        return 2;
    }
    const auto rom = load_hard_battle_rom(argv[1]);
    if (rom.empty()) {
        return 2;
    }
    cpu_reset(&replay.cpu);
    replay.cpu.rom = rom.data();
    replay.cpu.rom_size = static_cast<uint32_t>(rom.size());
    replay.cpu.apply_preview_patches = true;
    replay.audio.attach(replay.cpu.apu);
    replay.result = hard_battle_boot(&replay.cpu);
    if (replay.result != BOOT_CHECKPOINT || !select_character(replay, full_scenes)) {
        replay.report("opening-stop");
        return 1;
    }
    constexpr unsigned character_ids[] = {0, 1, 9, 6, 4, 3, 5, 2, 8, 7};
    const bool complete = run_story(replay, !route_only, full_scenes) &&
                          fighter_id(replay.cpu, player_id) == character_ids[replay.character];
    replay.report(complete ? "complete" : "story-stop");
    return complete ? 0 : 1;
}
