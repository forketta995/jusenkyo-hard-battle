#pragma once

// ---------------------------------------------------------------------------
// CAVEAT (see .cline/refactor-plan.md, Fase 1): these constants describe the
// runtime's PPU/raster timing model. They are NOT yet verified against
// canonical SNES hardware documentation (the wikibooks SNES page does not
// expose the full timing map and snesdev-wiki was unreachable when this was
// written). Do not export these as a "hardware API" until each value is
// verified. The values mirror the literals currently used in
// src/runtime/snes/snes_bus.cpp (cpu_advance_raster / read_bus $4212).
// ---------------------------------------------------------------------------

// Dots per scanline (NTSC model used by the runtime).
constexpr unsigned SNES_DOTS_PER_SCANLINE = 341;

// Scanlines per frame (NTSC model used by the runtime).
constexpr unsigned SNES_SCANLINES_PER_FRAME = 262;

// Dot at which horizontal blanking is reported in $4212 status.
constexpr unsigned SNES_HBLANK_DOT = 274;

// Scanline at which vertical blanking is reported in $4212 status.
constexpr unsigned SNES_VBLANK_SCANLINE = 225;

// Scanline at which the joypad latch is sampled when joypad_busy is set.
constexpr unsigned SNES_JOYPAD_LATCH_SCANLINE = 228;