#include "hard_battle_program.h"
#include "hard_battle_rom.h"
#include "snes_audio.h"

#include <memory>
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <utility>
#include <vector>

namespace {

bool boot_with_audio(Cpu65816 &cpu, SnesAudio &audio, std::span<const uint8_t> rom) {
    cpu_reset(&cpu);
    cpu.apply_preview_patches = true;
    cpu.rom = rom.data();
    cpu.rom_size = rom.size();
    audio.attach(cpu.apu);
    const auto boot = hard_battle_boot(&cpu);
    if (boot != BOOT_CHECKPOINT || cpu.ppu.registers[0] != 15) {
        std::cerr << "Audio boot stopped: " << boot << " at " << std::hex << cpu.pc
                  << " after " << std::dec << cpu.frame_count << " frames\n";
        return false;
    }
    audio.take_samples();
    return true;
}

constexpr unsigned cursor_move_frame = 211;
constexpr unsigned effect_end_frame = cursor_move_frame + 12;

unsigned scene_callback(const Cpu65816 &cpu) {
    const unsigned slot = cpu.work_ram[0x160];
    return cpu.work_ram[0x162 + slot] | (cpu.work_ram[0x163 + slot] << 8);
}

bool wait_on_title_then_start(Cpu65816 &cpu, SnesAudio &audio) {
    for (unsigned frame = 0; frame < 1300; ++frame) {
        if (hard_battle_preview_advance(&cpu) != BOOT_FRAME ||
            (frame > 60 && (scene_callback(cpu) != 0xA116 || cpu.ppu.registers[0] != 15))) {
            std::cerr << "The title stopped responding while idle at " << std::hex << cpu.pc << '\n';
            return false;
        }
        audio.take_samples();
    }
    cpu.joypad_input[0] = JOYPAD_START;
    for (unsigned frame = 0; frame < 32; ++frame) {
        if (hard_battle_preview_advance(&cpu) != BOOT_FRAME) {
            return false;
        }
        audio.take_samples();
        cpu.joypad_input[0] = 0;
    }
    return scene_callback(cpu) == 0xA1DB;
}

std::vector<int16_t> capture_idle_menu(Cpu65816 &cpu, SnesAudio &audio) {
    std::vector<int16_t> samples;
    for (unsigned frame = 0; frame < effect_end_frame; ++frame) {
        cpu.joypad_input[0] = frame == 180 ? JOYPAD_START : 0;
        if (hard_battle_preview_advance(&cpu) != BOOT_FRAME) {
            return {};
        }
        const auto block = audio.take_samples();
        if (frame >= cursor_move_frame - 1) {
            samples.insert(samples.end(), block.begin(), block.end());
        }
    }
    return samples;
}

bool advance_audio(Cpu65816 &cpu, SnesAudio &audio, unsigned frames,
                   uint16_t buttons = 0, std::vector<int16_t> *capture = nullptr) {
    cpu.joypad_input[0] = buttons;
    for (unsigned frame = 0; frame < frames; ++frame) {
        if (hard_battle_preview_advance(&cpu) != BOOT_FRAME) {
            std::cerr << "Options audio stopped at " << std::hex << cpu.pc << '\n';
            return false;
        }
        const auto block = audio.take_samples();
        if (capture) {
            capture->insert(capture->end(), block.begin(), block.end());
        }
    }
    return true;
}

bool tap_option_button(Cpu65816 &cpu, SnesAudio &audio, uint16_t buttons, unsigned delay = 12) {
    return advance_audio(cpu, audio, 1, buttons) && advance_audio(cpu, audio, delay);
}

bool open_options_with_audio(Cpu65816 &cpu, SnesAudio &audio, std::span<const uint8_t> rom) {
    if (!boot_with_audio(cpu, audio, rom) || !advance_audio(cpu, audio, 180) ||
        !tap_option_button(cpu, audio, JOYPAD_START, 40)) {
        return false;
    }
    for (unsigned item = 1; item <= 3; ++item) {
        if (!tap_option_button(cpu, audio, JOYPAD_RIGHT) || cpu.work_ram[0xF2] != item) {
            return false;
        }
    }
    return tap_option_button(cpu, audio, JOYPAD_START, 150) && scene_callback(cpu) == 0xA6F1;
}

std::vector<int16_t> capture_options_preview(Cpu65816 &cpu, SnesAudio &audio, std::span<const uint8_t> rom,
                                             unsigned row, unsigned number, bool activate) {
    if (!open_options_with_audio(cpu, audio, rom)) {
        return {};
    }
    for (unsigned item = 1; item <= row; ++item) {
        if (!tap_option_button(cpu, audio, JOYPAD_DOWN) || cpu.work_ram[0x1960] != item) {
            return {};
        }
    }
    for (unsigned index = 0; index < number; ++index) {
        if (!tap_option_button(cpu, audio, JOYPAD_RIGHT)) {
            return {};
        }
    }
    if (!advance_audio(cpu, audio, 120) ||
        !tap_option_button(cpu, audio, activate ? JOYPAD_A : 0)) {
        return {};
    }
    std::vector<int16_t> playback;
    if (!advance_audio(cpu, audio, 120, 0, &playback)) {
        return {};
    }
    return playback;
}

bool verify_options_audio(Cpu65816 &cpu, SnesAudio &audio, std::span<const uint8_t> rom) {
    for (unsigned row : {2u, 3u}) {
        std::vector<int16_t> previous;
        for (unsigned number : {0u, 1u}) {
            const auto idle = capture_options_preview(cpu, audio, rom, row, number, false);
            auto playing = capture_options_preview(cpu, audio, rom, row, number, true);
            const auto audible = std::ranges::count_if(playing, [](int16_t sample) {
                return std::abs(static_cast<int>(sample)) > 32;
            });
            if (idle.empty() || playing.size() != idle.size() || playing == previous || audible < 1000) {
                std::cerr << "Invalid options playback for row " << row << ", sample " << number << '\n';
                return false;
            }
            unsigned changed = 0;
            for (size_t sample = 0; sample < playing.size(); ++sample) {
                changed += std::abs(static_cast<int>(playing[sample]) - idle[sample]) > 32;
            }
            if (changed < 1000) {
                std::cerr << "Preview audio is indistinguishable from idle for row " << row
                          << ", sample " << number << '\n';
                return false;
            }
            previous = std::move(playing);
        }
    }
    std::vector<int16_t> menu_audio;
    if (!tap_option_button(cpu, audio, JOYPAD_START, 150) || scene_callback(cpu) != 0xA1DB ||
        !advance_audio(cpu, audio, 1, JOYPAD_LEFT, &menu_audio) ||
        !advance_audio(cpu, audio, 30, 0, &menu_audio)) {
        std::cerr << "Sound preview did not return to the title.\n";
        return false;
    }
    const auto audible = std::ranges::count_if(menu_audio, [](int16_t value) {
        return std::abs(static_cast<int>(value)) > 32;
    });
    std::cout << "Title cursor after sample playback: " << audible << " audible PCM samples.\n";
    return audible > 1000;
}

bool verify_sound_modes(Cpu65816 &cpu, SnesAudio &audio, std::span<const uint8_t> rom) {
    for (unsigned mode : {0u, 1u}) {
        if (!open_options_with_audio(cpu, audio, rom)) {
            std::cerr << "Unable to reopen options for sound mode verification.\n";
            return false;
        }
        for (unsigned row = 1; row <= 4; ++row) {
            if (!tap_option_button(cpu, audio, JOYPAD_DOWN) || cpu.work_ram[0x1960] != row) {
                std::cerr << "Unable to reach sound mode setting.\n";
                return false;
            }
        }
        if (!tap_option_button(cpu, audio, mode == 1 ? JOYPAD_RIGHT : 0) || cpu.work_ram[0xF4] != mode ||
            !tap_option_button(cpu, audio, JOYPAD_UP) || !tap_option_button(cpu, audio, JOYPAD_UP) ||
            cpu.work_ram[0x1960] != 2 || !tap_option_button(cpu, audio, JOYPAD_A, 90)) {
            std::cerr << "Unable to preview music in sound mode " << mode << ".\n";
            return false;
        }
        std::vector<int16_t> samples;
        if (!advance_audio(cpu, audio, 120, 0, &samples)) {
            return false;
        }
        unsigned stereo_frames = 0;
        unsigned audible_frames = 0;
        for (size_t index = 0; index + 1 < samples.size(); index += 2) {
            const int left = samples[index];
            const int right = samples[index + 1];
            audible_frames += std::abs(left) > 32 || std::abs(right) > 32;
            stereo_frames += std::abs(left - right) > 32;
        }
        std::cout << "Sound mode " << mode << ": " << audible_frames << " audible frames, "
                  << stereo_frames << " frames with distinct channels.\n";
        if (audible_frames < 1000 || (mode == 0 ? stereo_frames < 1000 : stereo_frames != 0)) {
            return false;
        }
    }
    return true;
}

bool verify_sound_catalog(Cpu65816 &cpu, SnesAudio &audio, std::span<const uint8_t> rom) {
    if (!open_options_with_audio(cpu, audio, rom)) {
        return false;
    }
    struct SoundSelector {
        unsigned row;
        unsigned selection;
        unsigned count;
    };
    constexpr SoundSelector selectors[] = {{2, 0x1968, 28}, {3, 0x1966, 79}};
    for (const auto &selector : selectors) {
        for (unsigned step = 0; step < selector.row && cpu.work_ram[0x1960] < selector.row; ++step) {
            if (!tap_option_button(cpu, audio, JOYPAD_DOWN)) {
                return false;
            }
        }
        if (cpu.work_ram[0x1960] != selector.row) {
            return false;
        }
        for (unsigned index = 0; index < selector.count; ++index) {
            if (cpu.work_ram[selector.selection] != index ||
                !tap_option_button(cpu, audio, JOYPAD_A, 90) ||
                scene_callback(cpu) != 0xA6F1 || !tap_option_button(cpu, audio, JOYPAD_RIGHT)) {
                std::cerr << "Sound selector " << selector.row << " stopped at sample " << std::dec << index << ".\n";
                return false;
            }
        }
        if (cpu.work_ram[selector.selection] != 0 ||
            !tap_option_button(cpu, audio, JOYPAD_LEFT) ||
            cpu.work_ram[selector.selection] != selector.count - 1) {
            std::cerr << "Sound selector " << selector.row << " did not wrap at its limits.\n";
            return false;
        }
    }
    return tap_option_button(cpu, audio, JOYPAD_START, 150) && scene_callback(cpu) == 0xA1DB;
}

} // namespace

int main(int argc, char **argv) {
    const bool options_only = argc == 3 && std::string_view(argv[2]) == "--options";
    if (argc != 2 && !options_only) {
        return 1;
    }
    const auto rom = load_hard_battle_rom(argv[1]);
    if (rom.empty()) {
        return 1;
    }
    const auto storage = std::make_unique<Cpu65816>();
    auto &cpu = *storage;
    SnesAudio audio;
    if (options_only) {
        return verify_options_audio(cpu, audio, rom) && verify_sound_modes(cpu, audio, rom) &&
               verify_sound_catalog(cpu, audio, rom) ? 0 : 1;
    }
    if (!boot_with_audio(cpu, audio, rom)) {
        return 1;
    }

    unsigned title_samples = 0;
    unsigned menu_samples = 0;
    unsigned fight_samples = 0;
    bool reached_fight = false;
    bool reached_continue = false;
    unsigned fight_frames = 0;
    std::vector<int16_t> menu_effect;
    size_t before_effect = 0;
    for (unsigned frame = 0; frame < 6000 && !reached_continue; ++frame) {
        switch (frame) {
        case 180: case 260: case 930: case 1350: cpu.joypad_input[0] = JOYPAD_START; break;
        case cursor_move_frame: cpu.joypad_input[0] = JOYPAD_RIGHT; break;
        case 224: cpu.joypad_input[0] = JOYPAD_LEFT; break;
        case 1200: cpu.joypad_input[0] = JOYPAD_A; break;
        default: cpu.joypad_input[0] = 0; break;
        }
        if (reached_fight) {
            if (fight_frames < 45) {
                cpu.joypad_input[0] = JOYPAD_RIGHT;
            } else if (fight_frames == 47 || fight_frames == 78) {
                cpu.joypad_input[0] = JOYPAD_B;
            }
            ++fight_frames;
        }
        const auto result = hard_battle_preview_advance(&cpu);
        if (result != BOOT_FRAME) {
            std::cerr << "Audio playback stopped: " << result << " at " << std::hex << cpu.pc
                      << " after " << std::dec << frame << " preview frames\n";
            return 1;
        }
        const unsigned scene = scene_callback(cpu);
        reached_fight |= scene == 0x66DA && cpu.work_ram[0x0D16] == 9;
        reached_continue = reached_fight && scene == 0x6DDA && cpu.work_ram[0x1900] == 2;
        const auto samples = audio.take_samples();
        if (frame >= cursor_move_frame - 1 && frame < effect_end_frame) {
            menu_effect.insert(menu_effect.end(), samples.begin(), samples.end());
            if (frame == cursor_move_frame - 1) {
                before_effect = samples.size();
            }
        }
        const auto audible = std::ranges::count_if(samples, [](int16_t sample) {
            return std::abs(static_cast<int>(sample)) > 32;
        });
        if (frame < 180) {
            title_samples += audible;
        } else if (frame >= 200 && frame < 260) {
            menu_samples += audible;
        } else if (reached_fight) {
            fight_samples += audible;
        }
    }
    if (!reached_continue || title_samples < 32000 || menu_samples < 8000 || fight_samples < 32000) {
        std::cerr << "Audio output did not cover the title, menu and fight: " << title_samples
                  << ", " << menu_samples << ", " << fight_samples
                  << "; reached Continue: " << reached_continue << '\n';
        return 1;
    }
    if (!boot_with_audio(cpu, audio, rom)) {
        return 1;
    }
    const auto idle_menu = capture_idle_menu(cpu, audio);
    if (!before_effect || idle_menu.size() <= before_effect || idle_menu.size() != menu_effect.size() ||
        !std::equal(menu_effect.begin(), menu_effect.begin() + before_effect, idle_menu.begin()) ||
        idle_menu == menu_effect) {
        std::cerr << "Moving the menu cursor did not produce a distinct sound effect.\n";
        return 1;
    }
    if (!boot_with_audio(cpu, audio, rom) || !wait_on_title_then_start(cpu, audio)) {
        std::cerr << "Start did not open the original menu after waiting on the title.\n";
        return 1;
    }
}
