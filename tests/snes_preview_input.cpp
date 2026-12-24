#include "snes_bus.h"
#include "snes_preview_input.h"

#include <iostream>

namespace {

bool check(bool condition, const char *description) {
    if (!condition) {
        std::cerr << description << '\n';
    }
    return condition;
}

uint16_t latched(Cpu65816 &cpu, unsigned port) {
    const auto address = 0x4218 + port * 2;
    return snes_bus::read_byte(&cpu, address) |
           (snes_bus::read_byte(&cpu, address + 1) << 8);
}

} // namespace

int main() {
    Cpu65816 cpu{};
    cpu_reset(&cpu);
    SnesPreviewInput input;
    bool ok = check(input.connect(0) && input.connect(27) && !input.connect(44),
                    "The first two devices must occupy separate ports.");
    input.keyboard({0, JOYPAD_LEFT}, true);
    input.keyboard({1, JOYPAD_RIGHT}, true);
    input.gamepad(0, JOYPAD_B);
    input.gamepad(27, JOYPAD_Y);
    input.script(1, JOYPAD_START);
    input.apply(cpu);
    ok &= check(cpu.joypad_input[0] == (JOYPAD_LEFT | JOYPAD_B) &&
                cpu.joypad_input[1] == (JOYPAD_RIGHT | JOYPAD_Y | JOYPAD_START),
                "Input sources must combine only within the assigned port.");

    snes_bus::write_byte(&cpu, 0x4200, 1);
    // Independent checkpoints for the runtime's NTSC model.
    cpu_advance_raster(&cpu, 273);
    ok &= check(!(snes_bus::read_byte(&cpu, 0x4212) & 0x40), "HBlank started early.");
    cpu_advance_raster(&cpu, 1);
    ok &= check(snes_bus::read_byte(&cpu, 0x4212) & 0x40, "Expected HBlank at dot 274.");
    cpu_advance_raster(&cpu, 225 * 341 - 275);
    ok &= check(!(snes_bus::read_byte(&cpu, 0x4212) & 0x81), "VBlank or auto-read started early.");
    cpu_advance_raster(&cpu, 1);
    ok &= check((snes_bus::read_byte(&cpu, 0x4212) & 0x81) == 0x81,
                "VBlank and auto-read must start on line 225.");
    cpu_advance_raster(&cpu, 3 * 341 - 1);
    ok &= check(cpu.joypad_busy && latched(cpu, 0) == 0, "Controller data latched early.");
    cpu_advance_raster(&cpu, 1);
    ok &= check(!cpu.joypad_busy, "Auto-read must finish on line 228.");
    ok &= check(latched(cpu, 0) == cpu.joypad_input[0] &&
                latched(cpu, 1) == cpu.joypad_input[1] &&
                latched(cpu, 2) == 0 && latched(cpu, 3) == 0,
                "SNES auto-read must latch independent controller words.");

    cpu_advance_raster(&cpu, (262 - 228) * 341 - 1);
    ok &= check(cpu.ppu.scanline == 261 && cpu.ppu.dot == 340, "Unexpected last dot of the frame.");
    cpu_advance_raster(&cpu, 1);
    ok &= check(cpu.ppu.scanline == 0 && cpu.ppu.dot == 0, "The next frame must start at line zero.");

    input.disconnect(0);
    input.gamepad(0, JOYPAD_X);
    input.apply(cpu);
    ok &= check(cpu.joypad_input[0] == JOYPAD_LEFT &&
                cpu.joypad_input[1] == (JOYPAD_RIGHT | JOYPAD_Y | JOYPAD_START),
                "Disconnect must clear only the removed device.");
    ok &= check(input.connect(44) && input.connect(27),
                "A new device must fill the vacant slot.");
    input.gamepad(44, JOYPAD_A);
    input.clear_keyboard();
    input.apply(cpu);
    ok &= check(cpu.joypad_input[0] == JOYPAD_A &&
                cpu.joypad_input[1] == (JOYPAD_Y | JOYPAD_START),
                "Focus loss must clear both keyboards without deleting other sources.");
    input.clear_gamepads();
    input.apply(cpu);
    ok &= check(cpu.joypad_input[0] == 0 && cpu.joypad_input[1] == JOYPAD_START,
                "Clearing physical devices must retain scripted input.");
    input.reset();
    input.apply(cpu);
    ok &= check(cpu.joypad_input[0] == 0 && cpu.joypad_input[1] == 0 &&
                input.connected(44) && input.connected(27),
                "Restart must clear masks and keep device assignments.");

    return ok ? 0 : 1;
}
