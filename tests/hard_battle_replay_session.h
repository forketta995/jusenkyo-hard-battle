#pragma once

#include "hard_battle_program.h"
#include "snes_audio.h"

#include <iostream>
#include <span>
#include <string_view>

namespace hard_battle_replay {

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
constexpr unsigned character_ids[] = {0, 1, 9, 6, 4, 3, 5, 2, 8, 7};

inline uint16_t word(const Cpu65816 &cpu, unsigned address) {
    return cpu.work_ram[address] | (cpu.work_ram[address + 1] << 8);
}

inline uint16_t scene(const Cpu65816 &cpu) {
    return word(cpu, 0x162 + cpu.work_ram[0x160]);
}

inline uint16_t fighter_id(const Cpu65816 &cpu, unsigned address) {
    return word(cpu, address) & 0x7FFF;
}

struct Replay {
    Cpu65816 cpu{};
    SnesAudio audio;
    unsigned matches_started = 0;
    unsigned rounds_won = 0;
    unsigned character = 0;
    BootResult result = BOOT_FRAME;

    bool boot(std::span<const uint8_t> rom) {
        cpu_reset(&cpu);
        cpu.rom = rom.data();
        cpu.rom_size = static_cast<uint32_t>(rom.size());
        cpu.apply_preview_patches = true;
        audio.attach(cpu.apu);
        result = hard_battle_boot(&cpu);
        return result == BOOT_CHECKPOINT;
    }

    bool advance(unsigned count, uint16_t buttons = 0, uint16_t second_buttons = 0) {
        cpu.joypad_input[0] = buttons;
        cpu.joypad_input[1] = second_buttons;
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

    bool tap_ports(uint16_t first, uint16_t second, unsigned delay) {
        return advance(1, first, second) && advance(delay);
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
                  << " input2=0x" << cpu.joypad_input[1]
                  << " player_state=0x" << word(cpu, 0x0D20)
                  << " opponent_state=0x" << word(cpu, 0x0D22)
                  << " script=0x" << word(cpu, 0x8E)
                  << " wram_progress=0x" << word(cpu, 0x1416)
                  << " bus=0x" << cpu.unmapped_address << std::dec << std::endl;
    }
};

inline bool select_character(Replay &replay, bool full_scenes) {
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

} // namespace hard_battle_replay
