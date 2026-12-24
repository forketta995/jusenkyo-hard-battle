#include "hard_battle_program.h"
#include "hard_battle_rom.h"
#include "hard_battle_replay_video.h"
#include "snes_audio.h"
#include "snes_frame.h"

#include <memory>
#include <algorithm>
#include <array>
#include <iostream>
#include <span>
#include <string_view>

namespace {
bool reads_open_bus_from_indirect_address() {
    Cpu65816 cpu{};
    cpu.data_bank = 1;
    cpu.work_ram[0] = 0x07;
    cpu.work_ram[1] = 0x20;
    cpu_load_accumulator_indirect_indexed_y(&cpu, 0);
    if (cpu.unmapped_access || cpu.accumulator != 0x2020) {
        return false;
    }
    cpu_load_accumulator_long(&cpu, 0x016000);
    return cpu.unmapped_access && cpu.unmapped_address == 0x016000;
}

bool respects_vram_write_window() {
    SnesPpu ppu{};
    ppu.scanline = 100;
    ppu.registers[0x15] = 0x80;
    ppu.vram_address = 1;
    if (!snes_ppu_write(ppu, 0x2118, 0x12) || !snes_ppu_write(ppu, 0x2119, 0x34) ||
        ppu.vram[2] != 0 || ppu.vram[3] != 0 || ppu.vram_address != 2) {
        return false;
    }
    ppu.scanline = 225;
    return snes_ppu_write(ppu, 0x2118, 0x56) && snes_ppu_write(ppu, 0x2119, 0x78) &&
           ppu.vram[4] == 0x56 && ppu.vram[5] == 0x78 && ppu.vram_address == 3;
}

bool advance_frames(Cpu65816 &cpu, int count, uint16_t buttons = 0) {
    cpu.joypad_input[0] = buttons;
    for (int i = 0; i < count; ++i) {
        if (hard_battle_continue(&cpu) != BOOT_FRAME) {
            std::cerr << "Execution stopped before the next frame at 0x" << std::hex << cpu.pc
                      << " after block 0x" << cpu.last_block
                      << " (opponent " << static_cast<unsigned>(cpu.work_ram[0x0D16])
                      << ", stage " << static_cast<unsigned>(cpu.work_ram[0x72]) << ").\n";
            return false;
        }
        if ((cpu.ppu.registers[5] & 7) != 1) {
            std::cerr << "The preview reached an unsupported background mode.\n";
            return false;
        }
    }
    return true;
}

uint16_t scene_callback(const Cpu65816 &cpu) {
    const unsigned slot = cpu.work_ram[0x160];
    return cpu.work_ram[0x162 + slot] | (cpu.work_ram[0x163 + slot] << 8);
}

bool has_dialogue_text(const SnesFrame &frame) {
    const auto start = frame.pixels.begin() + 144 * SnesFrame::width;
    return std::count_if(start, frame.pixels.end(), [](uint32_t pixel) { return pixel != 0; }) > 100;
}

bool select_ranma_from_menu(Cpu65816 &cpu, int cutscene_frames) {
    return advance_frames(cpu, 1, JOYPAD_START) && advance_frames(cpu, 669) &&
           advance_frames(cpu, 1, JOYPAD_START) && advance_frames(cpu, 269) &&
           advance_frames(cpu, 1, JOYPAD_A) && advance_frames(cpu, cutscene_frames) &&
           advance_frames(cpu, 1, JOYPAD_START);
}

bool start_fight_replay(Cpu65816 &cpu, int cutscene_frames, SnesAudio *audio = nullptr) {
    const auto *rom = cpu.rom;
    const auto rom_size = cpu.rom_size;
    cpu_reset(&cpu);
    cpu.rom = rom;
    cpu.rom_size = rom_size;
    cpu.apply_preview_patches = true;
    if (audio) {
        audio->attach(cpu.apu);
    }
    if (hard_battle_boot(&cpu) != BOOT_CHECKPOINT) {
        return false;
    }

    struct InputSpan {
        int frames;
        uint16_t buttons;
    };
    // Replay the inputs that triggered Akane's close-range counter.
    constexpr InputSpan approach[] = {
        {180, 0}, {4, JOYPAD_START}, {27, 0}, {1, JOYPAD_RIGHT}, {12, 0}, {1, JOYPAD_LEFT},
        {35, 0},
    };
    for (const auto &input : approach) {
        if (!advance_frames(cpu, input.frames, input.buttons)) {
            return false;
        }
    }
    return select_ranma_from_menu(cpu, cutscene_frames);
}

bool replay_close_range(Cpu65816 &cpu) {
    if (!start_fight_replay(cpu, 149) || !advance_frames(cpu, 454) ||
        !advance_frames(cpu, 57, JOYPAD_RIGHT)) {
        return false;
    }
    for (unsigned attack = 0; attack < 19; ++attack) {
        if (!advance_frames(cpu, 3, JOYPAD_B) || !advance_frames(cpu, 18)) {
            return false;
        }
    }
    const auto ranma_health = cpu.work_ram[0x0CC6] | (cpu.work_ram[0x0CC7] << 8);
    return scene_callback(cpu) == 0x66DA && ranma_health > 0 && ranma_health < 0x6000;
}

bool replay_retreat_during_exchange(Cpu65816 &cpu) {
    if (!start_fight_replay(cpu, 187)) {
        return false;
    }
    for (int remaining = 600; remaining > 0 &&
         !(scene_callback(cpu) == 0x36EC && cpu.ppu.registers[0] == 15); --remaining) {
        if (!advance_frames(cpu, 1)) {
            return false;
        }
    }
    if (scene_callback(cpu) != 0x36EC || !advance_frames(cpu, 49, JOYPAD_RIGHT) ||
        !advance_frames(cpu, 3)) {
        return false;
    }

    // Alternating attack and retreat reproduces the state that stopped at C03E71.
    constexpr uint16_t inputs[] = {
        JOYPAD_DOWN, JOYPAD_B, 0, JOYPAD_LEFT, JOYPAD_UP, 0, JOYPAD_UP,
        JOYPAD_RIGHT | JOYPAD_B, JOYPAD_RIGHT, JOYPAD_RIGHT | JOYPAD_A, JOYPAD_DOWN | JOYPAD_B,
        0, JOYPAD_RIGHT, JOYPAD_RIGHT, 0, JOYPAD_LEFT, JOYPAD_LEFT, 0, JOYPAD_LEFT, JOYPAD_B,
        0, JOYPAD_DOWN | JOYPAD_B, JOYPAD_A, JOYPAD_RIGHT, JOYPAD_DOWN, JOYPAD_RIGHT,
    };
    bool reacted_to_hit = false;
    for (const auto input : inputs) {
        for (int frame = 0; frame < 13; ++frame) {
            if (!advance_frames(cpu, 1, input)) {
                return false;
            }
            const auto state = cpu.work_ram[0x0D20] | (cpu.work_ram[0x0D21] << 8);
            reacted_to_hit |= state == 0x949B;
        }
    }
    return reacted_to_hit && scene_callback(cpu) == 0x66DA;
}

bool replay_akane_fighter_states(Cpu65816 &cpu, SnesAudio &audio) {
    if (!start_fight_replay(cpu, 149, &audio)) {
        return false;
    }
    for (int remaining = 760; remaining > 0 && scene_callback(cpu) != 0x66DA; --remaining) {
        if (!advance_frames(cpu, 1)) {
            return false;
        }
    }
    if (scene_callback(cpu) != 0x66DA || cpu.work_ram[0x0D16] != 9) {
        return false;
    }

    if (!advance_frames(cpu, 2, JOYPAD_START) || !advance_frames(cpu, 60) ||
        scene_callback(cpu) != 0x6D0E || !advance_frames(cpu, 2, JOYPAD_START) ||
        !advance_frames(cpu, 10) || scene_callback(cpu) != 0x66DA) {
        std::cerr << "Start did not pause and resume the first fight.\n";
        return false;
    }

    // Start each cartridge state on its first update. States C1:946B and
    // C1:947D use C0:3EFB on entry and C0:3F11 on following updates.
    constexpr uint16_t states[] = {0x946B, 0x947D, 0x9435, 0x9447, 0x9459};
    for (const auto state : states) {
        cpu.work_ram[0x0D20] = static_cast<uint8_t>(state);
        cpu.work_ram[0x0D21] = static_cast<uint8_t>(state >> 8);
        cpu.work_ram[0x0D2C] = cpu.work_ram[0x0D2D] = 0;
        if (!advance_frames(cpu, 24) || scene_callback(cpu) != 0x66DA) {
            std::cerr << "Akane's state at C1:" << std::hex << state << " did not finish updating.\n";
            return false;
        }
    }
    return true;
}

bool complete_and_retry_match(Cpu65816 &cpu, SnesFrame &frame) {
    if (!start_fight_replay(cpu, 149) || !advance_frames(cpu, 454) ||
        !advance_frames(cpu, 52, JOYPAD_RIGHT) || !advance_frames(cpu, 2) ||
        !advance_frames(cpu, 1, JOYPAD_B) || !advance_frames(cpu, 30) ||
        !advance_frames(cpu, 1, JOYPAD_B) || !advance_frames(cpu, 29) ||
        !advance_frames(cpu, 1, JOYPAD_UP)) {
        return false;
    }

    constexpr unsigned akane_rounds = 0x1900;
    const auto ranma_health = [&cpu] {
        return cpu.work_ram[0x0CC6] | (cpu.work_ram[0x0CC7] << 8);
    };
    bool started_next_round = false;
    for (int remaining = 2800; remaining > 0 && scene_callback(cpu) != 0x6DDA; --remaining) {
        if (!advance_frames(cpu, 1)) {
            return false;
        }
        started_next_round |= cpu.work_ram[akane_rounds] == 1 && ranma_health() == 0x6000;
    }
    if (!started_next_round || scene_callback(cpu) != 0x6DDA || cpu.work_ram[akane_rounds] != 2 ||
        !advance_frames(cpu, 60) || !snes_render_mode1(cpu.ppu, frame) ||
        std::ranges::all_of(frame.pixels, [](uint32_t pixel) { return pixel == 0; }) ||
        !advance_frames(cpu, 1, JOYPAD_A)) {
        return false;
    }
    for (int remaining = 650; remaining > 0; --remaining) {
        if (!advance_frames(cpu, 1)) {
            return false;
        }
        if (scene_callback(cpu) == 0x36EC && cpu.work_ram[akane_rounds] == 0 &&
            ranma_health() == 0x6000) {
            return true;
        }
    }
    return false;
}

constexpr uint16_t fight_callback = 0x66DA;
constexpr unsigned opponent_id = 0x0D16;

bool start_first_match(Cpu65816 &cpu, SnesAudio &audio) {
    if (!start_fight_replay(cpu, 149, &audio)) {
        return false;
    }
    for (int remaining = 760; remaining > 0 && scene_callback(cpu) != fight_callback; --remaining) {
        if (!advance_frames(cpu, 1)) {
            return false;
        }
    }
    return scene_callback(cpu) == fight_callback && cpu.work_ram[opponent_id] == 9;
}

void set_opponent_state(Cpu65816 &cpu, uint16_t state) {
    constexpr unsigned opponent_slot = 4;
    constexpr unsigned fighter_state = 0x0D1E + opponent_slot;
    constexpr unsigned state_started = 0x0D2A + opponent_slot;
    cpu.work_ram[fighter_state] = static_cast<uint8_t>(state);
    cpu.work_ram[fighter_state + 1] = static_cast<uint8_t>(state >> 8);
    cpu.work_ram[state_started] = cpu.work_ram[state_started + 1] = 0;
}

bool win_replay_round(Cpu65816 &cpu, uint16_t round_end_state = 0) {
    constexpr unsigned opponent_health = 0x0CC8;
    if (cpu.work_ram[opponent_health + 1] != 0x60) {
        return false;
    }
    // Force the result and let the cartridge run the round transition.
    cpu.work_ram[opponent_health] = cpu.work_ram[opponent_health + 1] = 0;
    if (round_end_state != 0) {
        set_opponent_state(cpu, round_end_state);
    }
    return true;
}

bool reach_next_match(Cpu65816 &cpu, uint16_t round_end_state = 0) {
    const uint8_t opponent = cpu.work_ram[opponent_id];
    unsigned completed_rounds = 0;
    for (int frame_count = 0; frame_count < 4200; ++frame_count) {
        const bool fighting = scene_callback(cpu) == fight_callback;
        if (fighting) {
            if (cpu.work_ram[opponent_id] != opponent && cpu.ppu.visible_display == 15) {
                return completed_rounds == 2;
            }
            if (cpu.work_ram[opponent_id] == opponent && completed_rounds < 2 &&
                win_replay_round(cpu, round_end_state)) {
                ++completed_rounds;
            }
        }
        if (!advance_frames(cpu, 1, !fighting && frame_count % 48 == 0 ? JOYPAD_START : 0)) {
            return false;
        }
    }
    std::cerr << "Transition timed out after " << completed_rounds << " rounds, callback 0x" << std::hex
              << scene_callback(cpu) << ", opponent " << static_cast<unsigned>(cpu.work_ram[opponent_id]) << ".\n";
    return false;
}

bool verify_match_input(Cpu65816 &cpu, SnesFrame &frame) {
    constexpr unsigned player_x = 0x072E;
    const uint8_t starting_x = cpu.work_ram[player_x];
    return advance_frames(cpu, 18, JOYPAD_RIGHT) && cpu.work_ram[player_x] != starting_x &&
           advance_frames(cpu, 45) && scene_callback(cpu) == fight_callback &&
           snes_render_mode1(cpu.ppu, frame) &&
           std::ranges::any_of(frame.pixels, [&frame](uint32_t pixel) {
               return pixel != frame.pixels.front();
           });
}

bool finish_story_and_reopen_menu(Cpu65816 &cpu, SnesFrame &frame) {
    constexpr uint16_t credits = 0xAB64;
    constexpr uint16_t closing_card = 0xAC59;
    constexpr uint16_t title = 0xA116;
    constexpr uint16_t menu = 0xA1DB;
    unsigned wins = 0;
    unsigned credits_frames = 0;
    unsigned closing_card_frames = 0;
    bool title_visible = false;
    for (unsigned tick = 0; tick < 24000; ++tick) {
        const auto scene = scene_callback(cpu);
        if (scene == fight_callback && wins < 2 && win_replay_round(cpu)) {
            ++wins;
        }
        credits_frames += scene == credits;
        closing_card_frames += scene == closing_card;
        if (scene == title && credits_frames >= 9000 && cpu.ppu.visible_display == 15 && !title_visible) {
            title_visible = snes_render_mode1(cpu.ppu, frame) &&
                            std::ranges::any_of(frame.pixels, [](uint32_t pixel) { return pixel != 0; });
        }
        if (title_visible && scene == menu) {
            return wins == 2;
        }
        const bool accepts_start = (scene == credits && credits_frames >= 9000) ||
                                   (scene == closing_card && closing_card_frames >= 120) ||
                                   (scene == title && title_visible);
        if (!advance_frames(cpu, 1, accepts_start && tick % 48 == 0 ? JOYPAD_START : 0)) {
            return false;
        }
    }
    return false;
}
}

bool start_story_match(Cpu65816 &cpu, SnesAudio &audio, unsigned match, uint8_t opponent) {
    if (!start_first_match(cpu, audio)) {
        return false;
    }
    for (unsigned current = 1; current < match; ++current) {
        if (!reach_next_match(cpu)) {
            return false;
        }
    }
    return cpu.work_ram[opponent_id] == opponent;
}

bool replay_opponent_attacks(Cpu65816 &cpu, SnesAudio &audio, unsigned match,
                             uint8_t opponent, std::span<const uint16_t> states,
                             int frames_per_attack = 24, bool verify_projectile_contact = false) {
    if (!start_story_match(cpu, audio, match, opponent)) {
        return false;
    }
    for (const auto state : states) {
        set_opponent_state(cpu, state);
        bool hit = false;
        for (int tick = 0; tick < frames_per_attack; ++tick) {
            if (!advance_frames(cpu, 1)) {
                return false;
            }
            if (verify_projectile_contact && !hit) {
                const unsigned attacker = cpu.work_ram[0x0C5E];
                hit = attacker >= 0x10 && attacker < 0x1A &&
                      cpu.work_ram[0x06B8 + attacker] == 0x6F && cpu.work_ram[0x06B9 + attacker] == 0x2E;
            }
        }
        if (scene_callback(cpu) != fight_callback || (verify_projectile_contact && !hit)) {
            std::cerr << "Match " << std::dec << match << " attack at C1:" << std::hex << state
                      << " did not finish updating.\n";
            return false;
        }
    }
    return true;
}

bool replay_genma_continue(Cpu65816 &cpu, SnesAudio &audio) {
    constexpr uint8_t genma = 5;
    constexpr unsigned player_hp = 0x0CC6;
    constexpr uint16_t continue_scene = 0x6DDA;
    if (!start_story_match(cpu, audio, 5, genma)) {
        return false;
    }
    unsigned losses = 0;
    for (int frames = 0; frames < 3000 && scene_callback(cpu) != continue_scene; ++frames) {
        if (scene_callback(cpu) == fight_callback && losses < 2 && cpu.work_ram[player_hp + 1] == 0x60) {
            cpu.work_ram[player_hp] = cpu.work_ram[player_hp + 1] = 0;
            ++losses;
        }
        if (!advance_frames(cpu, 1)) {
            return false;
        }
    }
    if (losses != 2 || scene_callback(cpu) != continue_scene ||
        !advance_frames(cpu, 60) || !advance_frames(cpu, 1, JOYPAD_A)) {
        return false;
    }
    for (int frames = 0; frames < 900; ++frames) {
        if (!advance_frames(cpu, 1)) {
            return false;
        }
        if (cpu.work_ram[opponent_id] == genma && cpu.work_ram[player_hp + 1] == 0x60 &&
            (scene_callback(cpu) == 0x36EC || scene_callback(cpu) == fight_callback)) {
            return true;
        }
    }
    return false;
}

bool verify_pad_presets(Cpu65816 &cpu, unsigned port) {
    const unsigned pad_type = 0x00F6 + port * 2;
    const unsigned selection = 0x1960 + port * 2;
    const unsigned first_assignment = 0x196A + port * 2;
    const unsigned preset_row = port == 0 ? 5 : 0;
    constexpr std::array<uint8_t, 7> presets[] = {
        {0, 2, 4, 3, 1, 1, 0},
        {0, 2, 0, 3, 1, 1, 4},
    };
    const auto tap = [&cpu, port](uint16_t button) {
        cpu.joypad_input[1] = port == 1 ? button : 0;
        const bool pressed = advance_frames(cpu, 1, port == 0 ? button : 0);
        cpu.joypad_input[1] = 0;
        return pressed && advance_frames(cpu, 12);
    };
    const auto matches = [&cpu, first_assignment](const auto &preset) {
        for (size_t index = 0; index < preset.size(); ++index) {
            if (cpu.work_ram[first_assignment + index * 4] != preset[index]) {
                return false;
            }
        }
        return true;
    };
    for (unsigned type = 0; type < std::size(presets); ++type) {
        if (cpu.work_ram[pad_type] != type && !tap(JOYPAD_RIGHT)) {
            return false;
        }
        if (!tap(JOYPAD_Y) || !matches(presets[type]) ||
            !tap(JOYPAD_DOWN) || cpu.work_ram[selection] != preset_row + 1 ||
            !tap(JOYPAD_RIGHT) || matches(presets[type]) ||
            !tap(JOYPAD_UP) || cpu.work_ram[selection] != preset_row ||
            !tap(JOYPAD_Y) || !matches(presets[type])) {
            std::cerr << "Controller " << port + 1 << " preset " << type
                      << " did not restore its original assignments.\n";
            return false;
        }
    }
    return true;
}

bool verify_options(Cpu65816 &cpu, const SnesFrame &title_menu, SnesFrame &options_frame, unsigned timer_setting) {
    constexpr unsigned menu_selection = 0x00F2;
    constexpr unsigned game_level = 0x1964;
    constexpr unsigned active_game_level = 0x00E8;
    constexpr unsigned time_limit = 0x00EA;
    constexpr unsigned options_selection = 0x1960;
    constexpr unsigned sound_mode = 0x00F4;
    constexpr unsigned pad_type = 0x00F6;
    constexpr unsigned pad_a_action = 0x196A;
    constexpr unsigned active_pad_a_mask = 0x00C4;
    constexpr unsigned ranma_y = 0x0768;
    constexpr uint8_t jump_action = 4;
    constexpr uint8_t jump_mask = 8;
    constexpr unsigned round_timer = 0x18FA;
    constexpr uint8_t initial_timers[] = {0x99, 0x99, 0x59, 0x29};
    constexpr uint16_t options_callback = 0xA6F1;
    constexpr uint16_t title_menu_callback = 0xA1DB;
    for (unsigned option = 1; option <= 3; ++option) {
        if (!advance_frames(cpu, 1, JOYPAD_RIGHT) || !advance_frames(cpu, 12) ||
            cpu.work_ram[menu_selection] != option) {
            std::cerr << "The title cursor did not reach menu item " << option << ".\n";
            return false;
        }
    }
    if (!advance_frames(cpu, 1, JOYPAD_START) || !advance_frames(cpu, 150)) {
        return false;
    }
    if (scene_callback(cpu) != options_callback || !snes_render_mode1(cpu.ppu, options_frame) ||
        title_menu.pixels == options_frame.pixels ||
        std::ranges::all_of(options_frame.pixels, [&options_frame](uint32_t pixel) {
            return pixel == options_frame.pixels.front();
        })) {
        std::cerr << "The title menu did not open a visible options screen.\n";
        return false;
    }

    unsigned selected_level = cpu.work_ram[game_level];
    for (unsigned change = 0; change < 4; ++change) {
        selected_level = (selected_level + 1) % 3;
        if (!advance_frames(cpu, 1, JOYPAD_RIGHT) || !advance_frames(cpu, 12) ||
            cpu.work_ram[game_level] != selected_level) {
            std::cerr << "The options screen did not cycle the difficulty.\n";
            return false;
        }
    }
    if (!advance_frames(cpu, 1, JOYPAD_DOWN) || !advance_frames(cpu, 12) ||
        cpu.work_ram[options_selection] != 1) {
        std::cerr << "The options screen did not change difficulty and select Time.\n";
        return false;
    }
    for (unsigned attempts = 0; attempts < 3 && cpu.work_ram[time_limit] != timer_setting; ++attempts) {
        if (!advance_frames(cpu, 1, JOYPAD_RIGHT) || !advance_frames(cpu, 12)) {
            return false;
        }
    }
    for (unsigned option = 2; option <= 4; ++option) {
        if (!advance_frames(cpu, 1, JOYPAD_DOWN) || !advance_frames(cpu, 12) ||
            cpu.work_ram[options_selection] != option) {
            std::cerr << "The options cursor did not reach Sound Mode.\n";
            return false;
        }
    }
    const uint8_t selected_sound = cpu.work_ram[sound_mode] ^ 1;
    if (!advance_frames(cpu, 1, JOYPAD_RIGHT) || !advance_frames(cpu, 12) ||
        cpu.work_ram[sound_mode] != selected_sound ||
        !advance_frames(cpu, 1, JOYPAD_DOWN) || !advance_frames(cpu, 12) ||
        cpu.work_ram[options_selection] != 5 || !verify_pad_presets(cpu, 0) || !verify_pad_presets(cpu, 1)) {
        std::cerr << "The options screen did not change sound mode and restore the pad presets.\n";
        return false;
    }
    const uint8_t selected_pad = cpu.work_ram[pad_type];
    if (!advance_frames(cpu, 1, JOYPAD_DOWN) || !advance_frames(cpu, 12) ||
        cpu.work_ram[options_selection] != 6) {
        std::cerr << "The options cursor did not reach the A-button assignment.\n";
        return false;
    }
    for (unsigned attempts = 0; attempts < 4 && cpu.work_ram[pad_a_action] != jump_action; ++attempts) {
        if (!advance_frames(cpu, 1, JOYPAD_RIGHT) || !advance_frames(cpu, 12)) {
            return false;
        }
    }
    if (cpu.work_ram[time_limit] != timer_setting || !advance_frames(cpu, 1, JOYPAD_START) ||
        !advance_frames(cpu, 150) || scene_callback(cpu) != title_menu_callback ||
        cpu.work_ram[active_game_level] != selected_level + 1 || cpu.work_ram[time_limit] != timer_setting ||
        cpu.work_ram[sound_mode] != selected_sound || cpu.work_ram[pad_type] != selected_pad ||
        cpu.work_ram[active_pad_a_mask] != jump_mask) {
        std::cerr << "Options did not preserve the selected settings on exit.\n";
        return false;
    }
    for (unsigned moves = 0; moves < 3 && cpu.work_ram[menu_selection] != 0; ++moves) {
        if (!advance_frames(cpu, 1, JOYPAD_LEFT) || !advance_frames(cpu, 12)) {
            return false;
        }
    }
    if (cpu.work_ram[menu_selection] != 0 || !select_ranma_from_menu(cpu, 149)) {
        return false;
    }
    bool initialized_round_timer = false;
    for (int frames = 0; frames < 760 && scene_callback(cpu) != fight_callback; ++frames) {
        if (!advance_frames(cpu, 1)) {
            return false;
        }
        initialized_round_timer |= cpu.work_ram[round_timer] == initial_timers[timer_setting];
    }
    if (scene_callback(cpu) != fight_callback || cpu.work_ram[active_game_level] != selected_level + 1 ||
        !initialized_round_timer) {
        std::cerr << "The first fight did not use the options selected in the menu (scene 0x"
                  << std::hex << scene_callback(cpu) << ", difficulty "
                  << static_cast<unsigned>(cpu.work_ram[active_game_level]) << ", timer 0x"
                  << static_cast<unsigned>(cpu.work_ram[round_timer]) << ").\n";
        return false;
    }
    const uint8_t floor_y = cpu.work_ram[ranma_y];
    if (!advance_frames(cpu, 12, JOYPAD_A) || cpu.work_ram[ranma_y] == floor_y) {
        std::cerr << "Ranma did not jump with the remapped A button.\n";
        return false;
    }
    const auto timer_before = cpu.work_ram[round_timer];
    if (!advance_frames(cpu, 90) || scene_callback(cpu) != fight_callback ||
        (timer_setting == 0 ? cpu.work_ram[round_timer] != timer_before : cpu.work_ram[round_timer] >= timer_before)) {
        std::cerr << "The round timer did not respect the selected mode.\n";
        return false;
    }
    return true;
}

int main(int argc, char **argv) {
    const bool options_only = argc == 4 && std::string_view(argv[2]) == "--options" &&
                              std::string_view(argv[3]).size() == 1 && argv[3][0] >= '0' && argv[3][0] <= '3';
    if (argc != 2 && !options_only) {
        return 1;
    }
    if (!reads_open_bus_from_indirect_address()) {
        std::cerr << "The indirect read did not preserve the open data bus.\n";
        return 1;
    }
    if (!respects_vram_write_window()) {
        std::cerr << "VRAM port writes did not respect blanking and address increments.\n";
        return 1;
    }
    const auto rom = load_hard_battle_rom(argv[1]);
    if (rom.empty()) {
        std::cerr << "The test could not read the local ROM.\n";
        return 1;
    }

    struct BootState {
        Cpu65816 cpu;
        SnesFrame frame;
        SnesFrame menu;
        SnesFrame one_player;
    };
    const auto state = std::make_unique<BootState>();
    auto &cpu = state->cpu;
    cpu_reset(&cpu);
    cpu.apply_preview_patches = true;
    cpu.rom = rom.data();
    cpu.rom_size = rom.size();
    std::ranges::fill(cpu.ppu.vram, 0xA5);
    if (hard_battle_boot(&cpu) != BOOT_CHECKPOINT || cpu.pc != 0xC005A1 ||
        cpu.delivered_irqs == 0 || cpu.ppu.registers[0] != 15) {
        std::cerr << "The main CPU did not reach the title fade's full-brightness frame.\n";
        return 1;
    }
    if (cpu.dma_bytes != 167776 ||
        !std::ranges::any_of(cpu.ppu.vram, cpu.ppu.vram + 0x4000,
                            [](uint8_t byte) { return byte != 0 && byte != 0xA5; }) ||
        !std::ranges::any_of(cpu.ppu.vram + 0xA000, cpu.ppu.vram + 0xC000,
                            [](uint8_t byte) { return byte != 0 && byte != 0xA5; })) {
        std::cerr << "The opening scene's tile and map data did not reach VRAM.\n";
        return 1;
    }
    if (!cpu.apu.driver_started || cpu.apu.driver_fault ||
        cpu.apu.acknowledged_packets != 14173 || cpu.apu.dsp[0x5D] != 0x1E) {
        std::cerr << "The SPC700 driver did not acknowledge the opening sound packets.\n";
        return 1;
    }
    auto &frame = state->frame;
    if (!snes_render_mode1(cpu.ppu, frame) ||
        std::ranges::count_if(frame.pixels, [](uint32_t pixel) { return pixel != 0; }) < 50000 ||
        std::ranges::all_of(frame.pixels, [&frame](uint32_t pixel) { return pixel == frame.pixels.front(); })) {
        std::cerr << "The title framebuffer does not contain the expected visible graphics.\n";
        return 1;
    }

    auto &menu = state->menu;
    if (!advance_frames(cpu, 180) || !advance_frames(cpu, 1, JOYPAD_START) ||
        !advance_frames(cpu, 30) || scene_callback(cpu) != 0xA1DB ||
        !snes_render_mode1(cpu.ppu, menu) || frame.pixels == menu.pixels) {
        std::cerr << "Start did not open the original title menu.\n";
        return 1;
    }
    if (options_only) {
        return verify_options(cpu, menu, frame, static_cast<unsigned>(argv[3][0] - '0')) ? 0 : 1;
    }
    constexpr unsigned menu_selection = 0xF2;
    if (!advance_frames(cpu, 1, JOYPAD_RIGHT) || !advance_frames(cpu, 12) ||
        cpu.work_ram[menu_selection] != 1 ||
        !advance_frames(cpu, 1, JOYPAD_LEFT) || !advance_frames(cpu, 35) ||
        cpu.work_ram[menu_selection] != 0) {
        std::cerr << "The controller did not move the selection between 1P and 2P.\n";
        return 1;
    }
    auto &one_player = state->one_player;
    if (!advance_frames(cpu, 1, JOYPAD_START) || !advance_frames(cpu, 90) ||
        scene_callback(cpu) != 0xB321 || cpu.ppu.registers[0] != 15 ||
        !snes_render_mode1(cpu.ppu, one_player) || menu.pixels == one_player.pixels) {
        std::cerr << "Confirming 1P did not reach the next scene at full brightness.\n";
        return 1;
    }
    if (!advance_frames(cpu, 330) || scene_callback(cpu) != 0xB551) {
        std::cerr << "The 1P scene did not keep running during its timer callback.\n";
        return 1;
    }
    if (!advance_frames(cpu, 249) || scene_callback(cpu) != 0xB578 ||
        !snes_render_mode1(cpu.ppu, one_player)) {
        std::cerr << "The 1P scene did not reach the dialogue.\n";
        return 1;
    }
    const uint8_t screen_layers = cpu.ppu.registers[0x2C];
    cpu.ppu.registers[0x2C] &= ~0x10;
    const bool rendered_backgrounds = snes_render_mode1(cpu.ppu, frame);
    cpu.ppu.registers[0x2C] = screen_layers;
    if (!rendered_backgrounds || frame.pixels == one_player.pixels) {
        std::cerr << "The 1P dialogue did not composite a visible object from OAM.\n";
        return 1;
    }
    if (!advance_frames(cpu, 1, JOYPAD_START) || !advance_frames(cpu, 17) ||
        scene_callback(cpu) != 0xB382 || cpu.ppu.registers[0] != 0) {
        std::cerr << "Start did not advance the dialogue through its fade to black.\n";
        return 1;
    }
    if (!advance_frames(cpu, 247) || scene_callback(cpu) != 0x79FE ||
        cpu.ppu.visible_display != 15 || !cpu.ppu.line_cgram_active ||
        std::ranges::equal(cpu.ppu.line_cgram[16], cpu.ppu.line_cgram[208]) ||
        !snes_render_mode1(cpu.ppu, frame) ||
        std::ranges::all_of(frame.pixels, [](uint32_t pixel) { return pixel == 0; })) {
        std::cerr << "The character screen did not render with its scanline palettes.\n";
        return 1;
    }
    constexpr unsigned character_cursor = 0x0A94;
    if (cpu.work_ram[character_cursor] != 0 ||
        !advance_frames(cpu, 1, JOYPAD_RIGHT) || !advance_frames(cpu, 6) ||
        cpu.work_ram[character_cursor] != 1 || !snes_render_mode1(cpu.ppu, menu) ||
        frame.pixels == menu.pixels ||
        !advance_frames(cpu, 1, JOYPAD_LEFT) || !advance_frames(cpu, 6) ||
        cpu.work_ram[character_cursor] != 0) {
        std::cerr << "The character cursor did not move between portraits.\n";
        return 1;
    }
    for (unsigned movement = 1; movement <= 10; ++movement) {
        if (!advance_frames(cpu, 1, JOYPAD_RIGHT) || !advance_frames(cpu, 6) ||
            cpu.work_ram[character_cursor] != movement % 10) {
            std::cerr << "The character cursor did not cycle over all ten portraits.\n";
            return 1;
        }
    }
    if (!advance_frames(cpu, 1, JOYPAD_A) || !advance_frames(cpu, 2) ||
        cpu.work_ram[0x06BA] != 0x80 || cpu.work_ram[0x06BB] != 0x7F ||
        !advance_frames(cpu, 59) || scene_callback(cpu) != 0x7AA9) {
        std::cerr << "The selected character was not confirmed before the next scene.\n";
        return 1;
    }
    if (!advance_frames(cpu, 198) || cpu.work_ram[0x0D14] != 0 ||
        scene_callback(cpu) != 0xB578 || !snes_render_mode1(cpu.ppu, frame) ||
        !has_dialogue_text(frame)) {
        std::cerr << "The selected Ranma did not appear in his opening dialogue.\n";
        return 1;
    }
    const auto portrait_end = frame.pixels.begin() + 136 * SnesFrame::width;
    if (!advance_frames(cpu, 790) || !snes_render_mode1(cpu.ppu, menu) ||
        !has_dialogue_text(menu) || std::equal(frame.pixels.begin(), portrait_end, menu.pixels.begin())) {
        std::cerr << "The Principal did not appear and reply to Ranma.\n";
        return 1;
    }
    if (!advance_frames(cpu, 2060) || !snes_render_mode1(cpu.ppu, one_player) ||
        !has_dialogue_text(one_player) || menu.pixels == one_player.pixels) {
        std::cerr << "The cutscene did not advance to its final narration.\n";
        return 1;
    }
    for (unsigned remaining = 760; remaining > 0 && scene_callback(cpu) != 0x66DA; --remaining) {
        if (!advance_frames(cpu, 1, JOYPAD_RIGHT)) {
            return 1;
        }
    }
    if (scene_callback(cpu) != 0x66DA || cpu.work_ram[0x0D16] != 9 ||
        !snes_render_mode1(cpu.ppu, frame) || frame.pixels == one_player.pixels) {
        std::cerr << "The cutscene did not transition into the first fight (task 0x" << std::hex
                  << scene_callback(cpu) << ", opponent " << static_cast<unsigned>(cpu.work_ram[0x0D16])
                  << ", display " << static_cast<unsigned>(cpu.ppu.visible_display) << ").\n";
        return 1;
    }
    constexpr unsigned ranma_x = 0x072E;
    constexpr unsigned akane_x = 0x0730;
    const auto starting_x = cpu.work_ram[ranma_x];
    const auto opponent_x = cpu.work_ram[akane_x];
    if (!advance_frames(cpu, 18, JOYPAD_RIGHT) || cpu.work_ram[ranma_x] <= starting_x ||
        cpu.work_ram[akane_x] == opponent_x || !snes_render_mode1(cpu.ppu, menu) ||
        frame.pixels == menu.pixels) {
        std::cerr << "The round did not respond to the player's movement and update the opponent.\n";
        return 1;
    }
    if (!replay_close_range(cpu)) {
        std::cerr << "Akane's close-range counter stopped the fight before the next exchange.\n";
        return 1;
    }
    if (!replay_retreat_during_exchange(cpu)) {
        std::cerr << "The fight did not continue through Ranma's close-range hit reaction.\n";
        return 1;
    }
    SnesAudio audio;
    if (!replay_akane_fighter_states(cpu, audio)) {
        std::cerr << "The fight did not continue through Akane's fighter states.\n";
        return 1;
    }
    if (!complete_and_retry_match(cpu, frame)) {
        std::cerr << "The first match did not advance through two losses, Continue, and a fresh round.\n";
        return 1;
    }
    if (!start_first_match(cpu, audio)) {
        std::cerr << "The story replay did not start the first fight.\n";
        return 1;
    }
    constexpr uint8_t king = 8;
    constexpr uint8_t transformed_pantyhose = 11;
    constexpr uint8_t gosunkugi = 2;
    constexpr uint8_t mousse = 4;
    constexpr uint8_t ryoga = 7;
    constexpr uint8_t pantyhose = 10;
    struct MatchTransition {
        uint8_t next_opponent;
        uint16_t round_end_state = 0;
        bool check_health_bars = false;
    };
    constexpr MatchTransition transitions[] = {
        {6}, {3}, {king}, {5}, {gosunkugi, 0, true}, {mousse, 0xA637, true},
        {ryoga, 0xA07F}, {pantyhose, 0xB22D}, {transformed_pantyhose, 0xC8BB},
    };
    unsigned match = 2;
    for (const auto &transition : transitions) {
        if (!reach_next_match(cpu, transition.round_end_state) ||
            cpu.work_ram[opponent_id] != transition.next_opponent ||
            !verify_match_input(cpu, frame)) {
            std::cerr << "The story replay did not reach a playable match " << std::dec << match << ".\n";
            return 1;
        }
        if (transition.check_health_bars && !both_health_bars_visible(frame)) {
            std::cerr << "The health bars were not visible at the start of match " << std::dec << match << ".\n";
            return 1;
        }
        ++match;
    }
    if (!finish_story_and_reopen_menu(cpu, frame)) {
        std::cerr << "The story replay did not reopen the title menu after the credits. Last callback: 0x"
                  << std::hex << scene_callback(cpu) << ".\n";
        return 1;
    }

    constexpr uint16_t shampoo_attacks[] = {0xAA5B, 0xAA49, 0xAAB5, 0xAAC7};
    constexpr uint16_t ukyo_attacks[] = {0x99F7, 0x9A03};
    constexpr uint16_t ukyo_follow_up_attacks[] = {0x991D, 0x990B};
    constexpr uint16_t king_attacks[] = {0xC1AF, 0xC299, 0xC2B5, 0xC2C1, 0xC2CD};
    constexpr uint16_t genma_attacks[] = {0xBCBB, 0xBDDB, 0xBDB7, 0xBBA1, 0xBBA7, 0xBC3D};
    constexpr uint16_t gosunkugi_attacks[] = {0xA613, 0xA607, 0xA4E7, 0xA5A7, 0xA5B3};
    constexpr uint16_t mousse_attacks[] = {0xA05B, 0xA04F, 0xA037, 0x9EEB, 0x9EFD, 0x9FE3, 0x9F57};
    constexpr uint16_t ryoga_attacks[] = {0xB209, 0xB159, 0xB191};
    constexpr uint16_t pantyhose_attacks[] = {0xC897, 0xC873, 0xC88B};
    constexpr uint16_t transformed_pantyhose_attacks[] = {0xCDD1, 0xCDAD, 0xCDC5};
    if (!replay_opponent_attacks(cpu, audio, 2, 6, shampoo_attacks) ||
        !replay_opponent_attacks(cpu, audio, 3, 3, ukyo_attacks, 90, true) ||
        !replay_opponent_attacks(cpu, audio, 3, 3, ukyo_follow_up_attacks) ||
        !replay_opponent_attacks(cpu, audio, 4, king, king_attacks) ||
        !replay_opponent_attacks(cpu, audio, 5, 5, genma_attacks) ||
        !replay_opponent_attacks(cpu, audio, 6, gosunkugi, gosunkugi_attacks) ||
        !replay_opponent_attacks(cpu, audio, 7, mousse, mousse_attacks) ||
        !replay_opponent_attacks(cpu, audio, 8, ryoga, ryoga_attacks) ||
        !replay_opponent_attacks(cpu, audio, 9, pantyhose, pantyhose_attacks) ||
        !replay_opponent_attacks(cpu, audio, 10, transformed_pantyhose, transformed_pantyhose_attacks)) {
        std::cerr << "An opponent attack replay failed.\n";
        return 1;
    }

    if (!replay_genma_continue(cpu, audio)) {
        std::cerr << "The replay did not reach Continue and a rematch after losing to Genma.\n";
        return 1;
    }

    if (!start_first_match(cpu, audio) || !reach_next_match(cpu) || cpu.work_ram[opponent_id] != 6 ||
        !advance_frames(cpu, 70, JOYPAD_RIGHT) || !advance_frames(cpu, 180, JOYPAD_DOWN) ||
        scene_callback(cpu) != fight_callback) {
        std::cerr << "Shampoo's close-range replay stopped the fight.\n";
        return 1;
    }

    if (!start_first_match(cpu, audio) || !reach_next_match(cpu) || !verify_match_input(cpu, frame) ||
        !reach_next_match(cpu) || !verify_match_input(cpu, frame) || !advance_frames(cpu, 300) ||
        !reach_next_match(cpu) || cpu.work_ram[opponent_id] != king || !verify_match_input(cpu, frame)) {
        std::cerr << "The replay with a longer third match did not reach a playable fourth match.\n";
        return 1;
    }
}
