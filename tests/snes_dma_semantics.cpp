// Characterization tests for the runtime's DMA size-counter and WRAM mirror
// semantics (refactor-plan.md, Fase 4). They pin the CURRENT runtime behavior
// so that a future, separately-approved hardware fix can be measured against
// them. Investigation only - no runtime behavior is changed here.
//
// Findings:
//  * DMA size: the runtime transfers exactly n bytes for a size register of n.
//    Real SNES hardware transfers n+1 bytes. A size of 0 makes the runtime's
//    do/while counter wrap and run away (65536 intended iterations) until it
//    hits an unmapped read; hardware would transfer a single byte.
//  * WRAM mirror: $00-$1FFF is mirrored for every bank whose bit 6 is clear
//    (banks $00-$3F, $60-$7F, $80-$BF, $E0-$FF). Banks $40-$5F and $C0-$DF are
//    excluded from the mirror and route to ROM instead. $7E/$7F give full 128K
//    access. The mirror does NOT extend beyond $1FFF.
//    (The hardware mirror scope is unverified - snesdev-wiki was unreachable.)

#include "snes_bus.h"

#include <iostream>

namespace {

bool check(bool condition, const char *description) {
    if (!condition) {
        std::cerr << description << '\n';
    }
    return condition;
}

bool dma_transfers_n_bytes() {
    Cpu65816 cpu{};
    cpu_reset(&cpu);
    // Channel 0: CPU->PPU (mode bit 7 clear), increment +1, fixed port offsets.
    snes_bus::write_byte(&cpu, 0x4300, 0x00); // control: mode 0
    snes_bus::write_byte(&cpu, 0x4301, 0x20); // PPU port base -> $2120 (safe mode7 register)
    snes_bus::write_byte(&cpu, 0x4302, 0x00); // source address low
    snes_bus::write_byte(&cpu, 0x4303, 0x01); // source address high -> $0100
    snes_bus::write_byte(&cpu, 0x4304, 0x00); // source bank 0 (WRAM mirror)
    snes_bus::write_byte(&cpu, 0x4305, 0x04); // size low = 4
    snes_bus::write_byte(&cpu, 0x4306, 0x00); // size high = 0
    const uint8_t source[] = {0x11, 0x22, 0x33, 0x44};
    for (unsigned i = 0; i < 4; ++i) {
        snes_bus::write_byte(&cpu, 0x000100 + i, source[i]); // fill through the mirror
    }
    const uint32_t before = cpu.dma_bytes;
    snes_bus::write_byte(&cpu, 0x420B, 0x01); // enable channel 0
    // Runtime semantics: exactly n = 4 bytes (hardware would transfer n + 1 = 5).
    bool ok = check(cpu.dma_bytes - before == 4,
                    "DMA size n must transfer n bytes in the runtime model.");
    ok &= check(cpu.ppu.registers[0x20] == 0x44,
                "The last transferred byte must land on the PPU port register.");
    ok &= check(snes_bus::read_byte(&cpu, 0x4305) == 0 && snes_bus::read_byte(&cpu, 0x4306) == 0,
                "The size counter must read back 0 after a full transfer.");
    ok &= check(snes_bus::read_byte(&cpu, 0x4302) == 0x04 && snes_bus::read_byte(&cpu, 0x4303) == 0x01,
                "The source address must advance by n.");
    return ok;
}

bool dma_size_zero_runs_until_unmapped() {
    Cpu65816 cpu{};
    cpu_reset(&cpu);
    // Same channel, but size = 0. Hardware transfers 1 byte; the runtime's
    // do/while wraps the 16-bit counter and runs until an unmapped read.
    // Source $0100 walks mirror WRAM ($0100-$1FFF), then the open-bus window
    // ($2000-$20FF), and stops at $2100, which the bus does not model.
    snes_bus::write_byte(&cpu, 0x4300, 0x00);
    snes_bus::write_byte(&cpu, 0x4301, 0x20);
    snes_bus::write_byte(&cpu, 0x4302, 0x00);
    snes_bus::write_byte(&cpu, 0x4303, 0x01);
    snes_bus::write_byte(&cpu, 0x4304, 0x00);
    snes_bus::write_byte(&cpu, 0x4305, 0x00); // size low = 0
    snes_bus::write_byte(&cpu, 0x4306, 0x00); // size high = 0
    snes_bus::write_byte(&cpu, 0x420B, 0x01); // enable channel 0
    bool ok = check(cpu.unmapped_access,
                    "A zero size counter must eventually hit an unmapped access.");
    ok &= check(cpu.unmapped_address == 0x002100,
                "The runaway must stop at the first unmapped PPU read ($2100).");
    ok &= check(cpu.dma_bytes == 0x2000,
                "The runtime transfers 0x2000 bytes for size 0 (hardware: 1).");
    return ok;
}

bool wram_mirror_and_full_access() {
    Cpu65816 cpu{};
    cpu_reset(&cpu);
    // The $00-$1FFF mirror: bank $00 offset $100 aliases $7E0100.
    snes_bus::write_byte(&cpu, 0x000100, 0xAB);
    bool ok = check(cpu.work_ram[0x100] == 0xAB,
                    "A mirrored write must reach the underlying WRAM cell.");
    ok &= check(snes_bus::read_byte(&cpu, 0x7E0100) == 0xAB,
                "$7E0100 must alias the mirrored WRAM cell.");
    ok &= check(snes_bus::read_byte(&cpu, 0x010100) == 0xAB,
                "Any bank with bit 6 clear must mirror $00-$1FFF.");
    // The mirror stops at $1FFF; $7E/$7F provide full 128K access.
    snes_bus::write_byte(&cpu, 0x7E1FFF, 0xCD);
    ok &= check(snes_bus::read_byte(&cpu, 0x001FFF) == 0xCD,
                "The mirror must reach up to $1FFF.");
    snes_bus::write_byte(&cpu, 0x7E2000, 0xEF); // work_ram[$2000], beyond the mirror
    snes_bus::write_byte(&cpu, 0x000050, 0x44); // re-latch the data bus to $44
    ok &= check(snes_bus::read_byte(&cpu, 0x002000) == 0x44,
                "$002000 must read the open-bus latch, not the WRAM mirror.");
    ok &= check(cpu.work_ram[0x2000] == 0xEF,
                "The $7E2000 write must land in the upper WRAM.");
    // $7F banks address the upper 64K of WRAM.
    snes_bus::write_byte(&cpu, 0x7F2000, 0x33);
    ok &= check(cpu.work_ram[0x12000] == 0x33,
                "$7F2000 must address the upper 64K of WRAM.");
    return ok;
}

bool bank_with_bit6_set_routes_to_rom() {
    Cpu65816 cpu{};
    cpu_reset(&cpu);
    uint8_t fake_rom[0x200] = {};
    fake_rom[0x100] = 0xBB;
    cpu.rom = fake_rom;
    cpu.rom_size = sizeof(fake_rom);
    snes_bus::write_byte(&cpu, 0x000100, 0xAA); // mirrored WRAM cell
    bool ok = check(cpu.work_ram[0x100] == 0xAA, "The mirrored cell must be written.");
    // Banks $40-$5F and $C0-$DF have bit 6 set: excluded from the mirror, they read ROM.
    ok &= check(snes_bus::read_byte(&cpu, 0x400100) == 0xBB,
                "Bank $40 must read ROM, not the WRAM mirror.");
    ok &= check(snes_bus::read_byte(&cpu, 0xC00100) == 0xBB,
                "Bank $C0 (bit 6 set) must also read ROM.");
    ok &= check(snes_bus::read_byte(&cpu, 0x000100) == 0xAA,
                "Bank $00 must still read the WRAM mirror.");
    return ok;
}

} // namespace

int main() {
    bool ok = dma_transfers_n_bytes();
    ok &= dma_size_zero_runs_until_unmapped();
    ok &= wram_mirror_and_full_access();
    ok &= bank_with_bit6_set_routes_to_rom();
    return ok ? 0 : 1;
}
