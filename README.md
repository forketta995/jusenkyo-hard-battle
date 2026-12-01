# Jusenkyo Hard Battle

A static recompilation preview for the SNES fighting game *Ranma ½: Hard
Battle*. The builder generates and compiles the game code on the player's
computer from a local ROM, on Windows, macOS or Linux.

## Playable progress

This table tracks the source checkout. Each published build lists its coverage
in its release notes.

| Edition | 1P · Ranma's story | 2P Versus | Team Challenge |
| --- | --- | --- | --- |
| USA revision 0 | `██████████` **10/10 wins** · Final victory and return to title verified by replay | `░░░░` **0/4** · Menu cursor verified | `░░░░` **0/4** · Gameplay pending |
| Japan revision 0 | `▓░░░░░░░░░` **0/10 wins** · First match, pause, Continue, and rematch verified | `░░░░` **0/4** · Gameplay pending | `░░░░` **0/4** · Gameplay pending |
| Europe (PAL) | `░░░░░░░░░░` **0/10 wins** · ROM profile pending | `░░░░` **0/4** · ROM profile pending | `░░░░` **0/4** · ROM profile pending |

`█` marks a verified win or milestone, `▓` a match with a verified start, and
`░` coverage still pending. For 2P and Team Challenge, the milestones are mode
entry, character or team selection, a playable match, and match results.

The USA and Japan previews use the cartridge's original sound driver. The USA
build can optionally load the Japanese title graphic from a second local ROM.

## Build and play

On Windows, use Python 3.11 or later and either Visual Studio 2019 or later with
the "Desktop development with C++" workload, or CMake 3.20 or later, Ninja and
64-bit MinGW-w64. Run the builder from a checkout or an extracted builder ZIP.

```powershell
python tools/build_hard_battle.py --rom 'C:\Games\Ranma Hard Battle (USA).sfc' --out 'build/preview-usa'
```

Open `build/preview-usa/hard_battle_preview.exe`. Use Enter for Start, the
arrow keys for movement, and Z and X for the SNES B and A buttons. Escape
closes the preview. F5 returns to the startup sequence.

### macOS and Linux (SDL3)

Use Python 3.11 or later, CMake 3.20 or later, Ninja, a C++20 compiler and
SDL3. On macOS, `brew install cmake ninja sdl3` with the Xcode command line
tools is enough. The same builder command works:

```sh
python3 tools/build_hard_battle.py --rom ~/Games/'Ranma 1-2 - Hard Battle (USA).sfc' --out build/preview-usa
./build/preview-usa/hard_battle_preview
```

The keyboard layout matches Windows. A gamepad also works: D-pad, Start,
South for B, East for A, Back to restart. F12 saves the current frame as a
BMP beside the executable.

`SNES_PREVIEW_SCRIPT="frame:command;..."` drives the preview without a
keyboard: a hex joypad mask held from that frame, `shot` to save the
presented window, or `quit`.

- [Local builder and requirements](docs/local-builder.md)
- [Developer build and controls](docs/hard-battle-reset.md)
- [Runtime architecture](docs/runtime-architecture.md)
- [Release preparation](docs/release.md)

The builder package contains source and configuration files. Supply your own
ROM to build and run the preview. The bundled SPC700 and DSP library comes
with its own [license and attribution](third_party/snes_spc/README.md).
