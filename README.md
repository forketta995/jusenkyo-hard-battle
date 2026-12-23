# Jusenkyo Hard Battle

A static recompilation preview for the SNES fighting game *Ranma ½: Hard
Battle*. The builder generates and compiles the game code on the player's
computer from a local ROM, on Windows, macOS or Linux.

## Playable progress

This table tracks the source checkout. Each published build lists its coverage
in its release notes.

| Edition | 1P | 2P Versus | Team Challenge | Options |
| --- | --- | --- | --- | --- |
| USA revision 0 | `██████████` **10/10 routes** · 100 match wins and title return verified by replay | `████` **4/4** · 100 matchups, 13 arenas | `████` **4/4** · 12 portraits, all 132 legal ordered matchups | `█████` **5/5 settings** · Both controller ports available |
| Japan revision 0 | `▓░░░░░░░░░` **0/10 routes** · Ranma's first match, pause, Continue, and rematch verified | `░░░░` **0/4** · Gameplay pending | `░░░░` **0/4** · Gameplay pending | `░░░░░` **0/5** · Pending |
| Europe (PAL) | `░░░░░░░░░░` **0/10 routes** · ROM profile pending | `░░░░` **0/4** · ROM profile pending | `░░░░` **0/4** · ROM profile pending | `░░░░░` **0/5** · ROM profile pending |

`█` marks a verified win or milestone, `▓` a match with a verified start, and
`░` coverage still pending. For 2P and Team Challenge, the milestones are mode
entry, character or team selection, a playable match, and match results.

On USA revision 0, replays verify all difficulty and timer settings, the
A/B controller presets and a custom jump assignment in the first fight.
The audio tests exercise the Music and Voice selectors and verify audio
playback and stereo/mono output. Both controller preset resets are verified
at the SNES input ports.

### USA 1P roster

The story replay verifies ten matches per playable character through the
credits and back to the main menu. Each round includes verified player movement,
visible health bars and attack inputs before its result is forced. All ten
routes also pass the extended scene replay. More extensive combat testing is
tracked separately from story progression.

| Character | Story wins | Credits and title |
| --- | --- | --- |
| Ranma | `██████████` 10/10 | Verified |
| Ranma-chan | `██████████` 10/10 | Verified |
| Akane | `██████████` 10/10 | Verified |
| Shampoo | `██████████` 10/10 | Verified |
| Mousse | `██████████` 10/10 | Verified |
| Ukyo | `██████████` 10/10 | Verified |
| Genma | `██████████` 10/10 | Verified |
| Gosunkugi | `██████████` 10/10 | Verified |
| King | `██████████` 10/10 | Verified |
| Ryoga | `██████████` 10/10 | Verified |

The first-match moveset probe exercises 63 input scenarios per character,
including attacks at different distances, airborne attacks, directional
combinations and repeated inputs. All 630 cases pass on the current USA
profile. The report records reached fighter states for further coverage work.
The special-command suite adds 183 input scenarios covering 61 documented
character-and-command combinations. All complete and reach their associated
fighter states across the timing variants. Detailed damage, animation timing
and interactions beyond the tested sequences still require validation.
See the [replay and moveset probe instructions](docs/hard-battle-reset.md#moveset-probes).

### USA 2P Versus

The local mode supports independent character selection, arena selection,
movement, attacks, pause/resume from either controller, best-of-three round
results and a return to character selection. The replay verifies 200 ordered
matches with both possible winners across all 100 character pairs and 13
arenas. A separate input-driven run completes the same 200 matches and 400
rounds using normal attacks. The special-command suite
covers 183 scenarios and all 61 command combinations on each of the two ports.
See the [Versus testing instructions](docs/hard-battle-reset.md#versus-replays).

### USA Team Challenge

Two players select five distinct fighters each from the twelve available
portraits. Each pair plays a best-of-three match in its original arena.
The final screen displays individual match results and the combined team
score, then returns to the title when either player presses Start.

The natural replay matrix completes 60 challenges, 300 matches and 600
rounds, covering all 132 legal ordered fighter pairs with both winners and
all 12 automatically selected arenas. The score matrix tests all 32
possible match-outcome sequences, including three-round matches, and checks
the recorded team score. Dedicated regression tests also cover duplicate
selection, cancellation and a simultaneous KO.

The Team Challenge combat probes exercise 183 documented special-command
scenarios per port for the ten regular portraits, plus 190 exploratory
input scenarios per port for the two additional portraits. See the
[Team Challenge testing instructions](docs/hard-battle-reset.md#team-challenge-replays).

The USA and Japan previews use the cartridge's original sound driver. The USA
build can optionally load the Japanese title graphic from a second local ROM.

## Build and play

On Windows, use Python 3.11 or later and either Visual Studio 2019 or later with
the "Desktop development with C++" workload, or CMake 3.20 or later, Ninja and
64-bit MinGW-w64. Run the builder from a checkout or an extracted builder ZIP.

```powershell
python tools/build_hard_battle.py --rom 'C:\Games\Ranma Hard Battle (USA).sfc' --out 'build/preview-usa'
```

Open `build/preview-usa/hard_battle_preview.exe`. Use Enter for Start and the
arrow keys for the D-pad. The keyboard maps Z, X, A, S, Q and W to the SNES
buttons B, A, Y, X, L and R, respectively. Escape closes the preview.
F5 returns to the startup sequence.

The local preview supports two independent SNES input ports. Windows accepts
XInput-compatible gamepads and the SDL3 host accepts SDL gamepads. Connected
devices occupy the first available port and keep their assignment until
removed. The two players can also share a keyboard:

| SNES input | Player 1 | Player 2 |
| --- | --- | --- |
| Directions | Arrow keys | I, J, K, L |
| B, A, Y, X | Z, X, A, S | N, M, H, U |
| L, R | Q, W | Y, O |
| Start | Enter | P |
| Select | Tab | B |

### macOS and Linux (SDL3)

Use Python 3.11 or later, CMake 3.20 or later, Ninja, a C++20 compiler and
SDL3. On macOS, `brew install cmake ninja sdl3` with the Xcode command line
tools is enough. The same builder command works:

```sh
python3 tools/build_hard_battle.py --rom ~/Games/'Ranma 1-2 - Hard Battle (USA).sfc' --out build/preview-usa
./build/preview-usa/hard_battle_preview
```

The keyboard layout matches Windows. For gamepads, South, East, West and North
map to B, A, Y and X. The shoulder buttons map to L and R. Back maps to
Select, and F5 restarts the preview. Use F12 to save the current frame as a
BMP beside the executable.

`SNES_PREVIEW_SCRIPT="frame:command;..."` drives the preview without a
keyboard: a hex joypad mask held from that frame (optionally followed
by a comma and second-port mask), `shot` to save the
presented window, or `quit`.

- [Local builder and requirements](docs/local-builder.md)
- [Developer build and controls](docs/hard-battle-reset.md)
- [Runtime architecture](docs/runtime-architecture.md)
- [Release preparation](docs/release.md)

The builder package contains source and configuration files. Supply your own
ROM to build and run the preview. The bundled SPC700 and DSP library comes
with its own [license and attribution](third_party/snes_spc/README.md).
