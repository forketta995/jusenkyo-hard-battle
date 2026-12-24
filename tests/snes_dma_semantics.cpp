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
    snes_bus::write_byte(&cpu, 0x4301, 0x20); // PPU port base -> $2120 (CGRAM data)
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

bool dma_zero_size_transfers_full_bank() {
    Cpu65816 cpu{};
    cpu_reset(&cpu);
    // Increment from $7E0100 through $7EFFFF and wrap to $7E0000-$7E00FF.
    cpu.work_ram[0x00FF] = 0x55;
    snes_bus::write_byte(&cpu, 0x4301, 0x20);
    snes_bus::write_byte(&cpu, 0x4303, 0x01);
    snes_bus::write_byte(&cpu, 0x4304, 0x7E);
    snes_bus::write_byte(&cpu, 0x4305, 0);
    snes_bus::write_byte(&cpu, 0x4306, 0);
    snes_bus::write_byte(&cpu, 0x420B, 1);
    bool ok = check(!cpu.unmapped_access && cpu.dma_bytes == 0x10000,
                    "Zero DMA count must transfer a full 64 KiB from mapped WRAM.");
    ok &= check(cpu.ppu.registers[0x20] == 0x55, "The last byte must come from $7E00FF.");
    ok &= check(snes_bus::read_byte(&cpu, 0x4302) == 0 && snes_bus::read_byte(&cpu, 0x4303) == 1,
                "The source offset must wrap back to $0100.");
    return ok;
}

bool dma_stops_at_unmapped_source() {
    Cpu65816 cpu{};
    cpu_reset(&cpu);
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
                    "Bank $00 must report the unsupported source read.");
    ok &= check(cpu.unmapped_address == 0x002100,
                "DMA must stop at the first unmapped PPU read ($2100).");
    ok &= check(cpu.dma_bytes == 0x2000,
                "Exactly 0x2000 bytes precede the unsupported read.");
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
    for (unsigned bank : {0x00, 0x3F, 0x80, 0xBF}) {
        ok &= check(snes_bus::read_byte(&cpu, (bank << 16) | 0x0100) == 0xAB,
                    "Banks $00-$3F and $80-$BF must mirror low WRAM.");
    }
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
    // The WRAM mirror covers $00-$3F and $80-$BF. Banks $7E/$7F map full WRAM.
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
    ok &= dma_zero_size_transfers_full_bank();
    ok &= dma_stops_at_unmapped_source();
    ok &= wram_mirror_and_full_access();
    ok &= bank_with_bit6_set_routes_to_rom();
    return ok ? 0 : 1;
}
