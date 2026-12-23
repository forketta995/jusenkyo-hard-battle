#pragma once

#include <cstdint>

// ---------------------------------------------------------------------------
// CAVEAT (see .cline/refactor-plan.md, Fase 1): these names describe the
// runtime's bus model, NOT verified SNES hardware. The wikibooks SNES page
// does not expose the full I/O map and snesdev-wiki was unreachable when this
// was written. Do not export these as a "hardware API" until each name is
// verified against canonical documentation. The values mirror the literals
// currently used in src/runtime/snes/snes_bus.cpp and snes_hdma.cpp.
//
// Ranges covered: $4200-$421F (CPU I/O), $2100-$2133 (PPU), $2140-$217F (APU),
// $4300-$437F (DMA). Only registers the runtime actually models are named.
// ---------------------------------------------------------------------------

// --- PPU registers $2100-$2133 ---
constexpr uint16_t SNES_PPU_BASE = 0x2100; // first PPU register modeled by the runtime
constexpr uint16_t SNES_PPU_END = 0x2133;  // last PPU register modeled by the runtime

// --- APU registers $2140-$217F ---
constexpr uint16_t SNES_APU_BASE = 0x2140; // first APU register (sound)
constexpr uint16_t SNES_APU_END = 0x217F;  // last APU register

// --- CPU I/O window $4200-$421F ---
// $4200-$420D is backed by cpu_io[] (14 slots, indices 0..13).
constexpr uint16_t SNES_IO_NMI_ENABLE = 0x4200;     // NMITIMIN (cpu_io[0])
constexpr uint16_t SNES_IO_CPU_WINDOW_END = 0x420D; // last register backed by cpu_io[]
constexpr uint16_t SNES_IO_CSTAR = 0x4203;          // write latches multiply/divide operands
constexpr uint16_t SNES_IO_DIV = 0x4206;            // write triggers divide/remainder
constexpr uint16_t SNES_IO_DMA_ENABLE = 0x420B;     // write runs enabled DMA channels
constexpr uint16_t SNES_IO_RDOPSTB = 0x4211;        // read returns+clears timer IRQ status
constexpr uint16_t SNES_IO_RDSTAT = 0x4212;         // HBlank/VBlank/joypad-busy status
constexpr uint16_t SNES_IO_RDIO = 0x4213;           // read returns cpu_io[1]
constexpr uint16_t SNES_IO_RD_DIV_LOW = 0x4214;     // division quotient, low byte
constexpr uint16_t SNES_IO_RD_DIV_HIGH = 0x4215;    // division quotient, high byte
constexpr uint16_t SNES_IO_RD_MUL_LOW = 0x4216;     // multiply/divide remainder, low byte
constexpr uint16_t SNES_IO_RD_MUL_HIGH = 0x4217;    // multiply/divide remainder, high byte
constexpr uint16_t SNES_IO_JOYPAD_0 = 0x4218;       // first joypad read register ($4218-$421F)

// --- DMA registers $4300-$437F ---
constexpr uint16_t SNES_DMA_REGS_BASE = 0x4300; // first DMA register block
constexpr uint16_t SNES_DMA_REGS_END = 0x437F;  // last DMA register block