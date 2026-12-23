# Hard Battle title preview

The first target is the unmodified SNES USA revision 0. In the Jusenkyo
workspace the ROM stays in `../roms/` and is checked against the SHA-256 in
`config/hard_battle_usa/rom.toml`.
The Japanese revision 0 can be compiled with the same tools and its own
`config/hard_battle_jpn/` profile. Use a different build directory to keep
the Japanese and USA previews available side by side.
See [Runtime architecture](runtime-architecture.md) for the shared SNES code,
the Windows host, and the per-game integration.

## Build and run on Windows

Use Python 3.11 or later, CMake, Ninja, and a C/C++ compiler. Run these commands
from `jusenkyo-hard-battle/`. For a standalone checkout, set `$hardBattleRom`
to the absolute path of your local ROM.

```powershell
$hardBattleRom = (Get-Item -LiteralPath '../roms/Ranma 1-2 - Hard Battle (USA).sfc').FullName
cmake -B build -G Ninja "-DRAMMA_HARD_BATTLE_ROM=$hardBattleRom"
cmake --build build
.\build\ramma_recomp.exe
```

On Windows, open `build/hard_battle_preview.exe`. It reads the same configured
ROM as the headless executable. Wait for **PUSH START BUTTON**, then press Enter
to open the title menu. The preview keeps the title active while idle. Use
the arrow keys to move the selection and Enter to
confirm 1P. Press Enter during the opening dialogue to move on to **PLAYER
SELECT**. Use Left and Right to cycle through the ten portraits and X to
confirm. Choose the portrait at the top to see Ranma's first cutscene.
The dialogue advances automatically. Enter skips the rest of the cutscene.
Wait for the first round, then use Left and Right to move and Z for the
SNES B attack. Enter pauses and resumes the fight. After losing the match,
use Up and Down on **CONTINUE?**
and press X to confirm. **YES** restarts the match. **NO** opens the final
screen, from which X returns to the title. Press F5 to restart from the
title or Escape to close the window.

To open **Options** on USA revision 0, select the fourth entry from the title
menu and press Enter. Use Up and Down to select a setting, Left and Right to
change its value, and Enter to return to the title menu. The pad assignments
use the SNES button names shown in the [keyboard mapping](../README.md#build-and-play).
For Music and Voice, choose a number with Left and Right, then press a SNES
face button (for example X on the keyboard, mapped to SNES A) to play it.
To compare Stereo and Mono, change Sound Mode and play a music sample again.
Choose Pad Control and press the key mapped to SNES Y (A on the keyboard)
to restore the selected Type A or Type B preset.

For Windows playtesting, keep `hard_battle_preview.exe` and `ramma_spc.dll`
in the same folder. Each tester puts the absolute path of their own USA
revision 0 ROM on one line in `hard_battle_rom_path.txt` beside the executable.
The SPC library source and license are in `third_party/snes_spc/`.

The build verifies the ROM, reads its reset vector, and translates the reachable
startup blocks through the configured checkpoints in
`build/src/generated/hard_battle_usa/reset.c`. It compiles this C alongside the C++
runtime. At launch, the program reads the ROM for data and checks its size and
CRC-32 against the ROM used to build the executable. Pass a ROM path as the
first argument to override the path recorded by CMake.

With zero-initialized work RAM, the executable should report:

```text
Hard Battle
1. ROM verified.
2. Startup memory initialized.
3. Audio program copied to the sound chip (5490 bytes).
   The audio driver initialized its DSP registers and timers.
   The audio driver acknowledged 14173 command and data packets.
4. Opening scene graphics prepared (167776 DMA bytes, including VRAM clearing).
5. Headless boot test complete.
```

On cold boot, the generated code prepares work RAM and loads the initial
video and CPU registers from cartridge tables. The game's native upload
routine sends its audio program through the four APU ports into sound RAM.
The Windows preview runs the uploaded driver on the clocked SPC700 and DSP
from `snes_spc`. The main CPU exchanges commands and sample data through the
four ports, and the DSP renders 32 kHz stereo PCM from the cartridge's sound
banks. The preview queues the samples to the default Windows audio output.
Headless boot diagnostics use the port-driven SPC700 startup path to report
program upload and packet acknowledgments.

The game's native video command queue clears VRAM and uploads opening-scene
tiles and tilemaps. The code follows the game's stack-based scene and
decompression dispatches. The raster model delivers timer interrupts and
executes the game's title fade. The preview resumes the translated code on
each frame and feeds keyboard input through the SNES controller registers.
The Mode 1 renderer composes each visible frame from VRAM, CGRAM, and the
active registers. The renderer also composites the main-screen sprites from
OAM, their VRAM tiles, and their CGRAM palettes. The original title menu
and 1P dialogue run through the game's code. The original character select
screen then loads its portraits, cursor and graphics. Horizontal DMA applies
its palette changes by scanline. When the main-screen layers change during
active display, the renderer also uses the layer mask and scroll positions
captured at the start of each scanned line. Raster timing is approximate at
native block boundaries and the compositor uses the Mode 1 main screen.

Ranma's opening cutscene uses the same 1P script runner. The translated game
loads each portrait and types dialogue through its original text callbacks,
then scrolls and fades the scene before the match. The test covers the full
sequence from character confirmation through arena entry and movement.
The Windows preview selects the original opponent lineup that starts with
Akane for Ranma, so the first fight uses the verified arena and opponent.
The fight runs the cartridge's movement, animation, AI, and damage routines.
With the clocked SPC700 attached, the arena waits for the announcer through
the game's original sound protocol.
Round results, the rematch and the continue menu use the original game code.
In the USA preview, wins in the first nine matches load the next opponent and
arena from the cartridge. A replay checks each transition, movement and visible
frames. After the tenth win, it lets the credits run, advances the ending with
Start and checks that the title is visible and Start opens the main menu.

The object layout and draw order were checked against the
[ares object implementation](https://github.com/ares-emulator/ares/blob/master/ares/sfc/ppu/object.cpp).
The horizontal DMA table handling follows the behavior documented in the
[ares DMA implementation](https://github.com/ares-emulator/ares/blob/master/ares/sfc/cpu/dma.cpp).

The block move implementation follows the operand encoding in the
[W65C816S datasheet](https://www.westerndesigncenter.com/wdc/documentation/w65c816s.pdf).
The video register behavior can be cross-checked in the
[ares PPU implementation](https://github.com/ares-emulator/ares/blob/master/ares/sfc/ppu/io.cpp).
The VRAM port increments its address counter during active display while
ignoring memory writes, as documented in the
[SNES PPU register reference](https://snes.nesdev.org/wiki/PPU_registers#VRAM_data).
The port handshakes are described in
[Booting the SPC700](https://snes.nesdev.org/wiki/Booting_the_SPC700).

## Roster replay

The USA test build includes `hard_battle_story_replay`. Run the full roster
from the repository root with the Python coordinator. Use the same build
directory and verified ROM selected for CMake.

```powershell
python tools/replay_roster.py --exe build/hard_battle_story_replay.exe --rom $hardBattleRom --out build/roster.json
```

By default, four independent processes replay the ten selectable routes with
movement and attack inputs before forcing a round result. Add `--route-only`
to focus on the cartridge's story transitions, `--full-scenes` to allow
dialogue and endings time to play before pressing Start, or repeat `--cursor` with
portrait indices 0 through 9 to investigate individual routes. The JSON
report records each match and the first execution stop for every character.
The replay verifies the credits and the return to a visible title menu.
The `roster` CTest label runs each character as a separate test.

## Moveset probes

The USA test build also includes `hard_battle_move_probe`. It boots the
cartridge and enters a fresh first match for each case. The Python coordinator
discovers the available input sequences and runs them in independent processes
across the ten playable characters.

```powershell
python tools/probe_movesets.py --exe build/hard_battle_move_probe.exe --rom $hardBattleRom --out build/moveset-report.json
```

The cases vary distance, attack buttons, crouching, jumping, directional
combinations, holding and repeating buttons. The report records the inputs,
observed fighter states, frame numbers, and execution stops. Use
`--retry-report build/moveset-report.json` with a separate output path to repeat
only incomplete cases after a fix and retain the other results in the new
report. Use `--cursor` and `--scenario` to select
individual cases, or call the executable directly with the ROM, portrait index
and scenario name. Run `hard_battle_move_probe.exe --list-scenarios` to see the
available names.

Coverage reflects the states actually reached by each input sequence. The
reports also identify natural round endings and incomplete approach conditions
for targeted follow-up.
The `moveset` CTest label runs the cases that previously stopped in
Genma's movement, Mousse's aerial attacks, or the charged attacks of Mousse
and Ukyo.

### Special commands

The USA revision 0 catalog follows the default SNES controls documented in the
[original manual](https://www.notice-facile.com/en/manual/3159576/rumic%2Bsoft%2Branma-1-2-hard-battle)
and cross-checked against the [Ryouga guide](https://gamefaqs.gamespot.com/snes/588600-ranma-1-2-hard-battle/faqs/9144).
It includes charged button releases (60, 90, 120 and 180 frames, plus a
guarded variant), simultaneous attacks, rapid taps, distant directional
attacks, diagonal aerial attacks and double jumps. Each character has its
own supported command list.

The inputs below use the original Type A SNES layout. Forward and back are
relative to the other fighter. Release commands start by holding B.

| Fighter | Release with direction | Other inputs |
| --- | --- | --- |
| Ranma | Down, forward or back | Y+B, rapid Y or B, diagonal jump then down+B, diagonal double jump |
| Ranma-chan | Down, forward or back | Y+B, rapid Y or B, diagonal jump then down+B, diagonal double jump |
| Akane | Forward or back | Y+B, distant forward+B |
| Shampoo | Forward or back | Y+B, diagonal jump then down+B, diagonal double jump |
| Mousse | Forward or back | Distant forward+B, rapid Y or B, jump then down+B |
| Ukyo | Down, forward or back | Distant forward+B |
| Genma | Forward or back | Close Y+B, rapid Y or B |
| Gosunkugi | Forward or back | Y+B |
| King | Forward or back | Backward jump then down+B |
| Ryoga | A down, forward or back release is tested | Y+B, distant forward+B, diagonal jump then down+B |

Across the tested variants, the probe uses X to jump, Y and B for attacks,
and L for the guarded charge.

```powershell
python tools/probe_movesets.py --exe build/hard_battle_move_probe.exe --rom $hardBattleRom --out build/special-moves.json --specials
```

The 183 scenarios cover 61 character-and-command combinations across the ten
selectable fighters. The report checks for a recorded USA fighter state
associated with each command in at least one timing variant. An interrupted
attempt can complete without reaching that state; an execution stop or a
command with no observed state makes the full probe fail. These observations
track input and state coverage; damage, animation and timing equivalence
require separate validation. The `specials` CTest label runs the two charged
attack regressions. Use `--list-special-scenarios` on the executable to list
the portrait-specific cases. With `--retry-report`, an unobserved command
group repeats all of its selected timing variants.

## Versus replays

In the USA local 2P mode, select each portrait and confirm using that
player's Start button. Use either controller to navigate the arena grid and
confirm the arena. After the match, the original selection screen returns.
Both controllers can pause and resume the match. See the [keyboard and
gamepad mappings](../README.md#build-and-play).

```powershell
python tools/replay_versus.py --exe build/hard_battle_versus_replay.exe --rom $hardBattleRom --out build/versus.json
python tools/replay_versus.py --exe build/hard_battle_versus_replay.exe --rom $hardBattleRom --out build/versus-natural.json --natural
```

The default matrix runs both possible winners for every ordered portrait
pair, including mirror matches, and distributes the matches across the 13
arena choices. It verifies control independence, rendered health bars,
attacks, pause/resume, round transitions and return to selection. Only the
test harness forces the round results. Add `--natural` to inflict damage and
win with controller inputs. The natural matrix completes 200 matches and
400 rounds across the same roster and arena choices. Add `--mirror` to focus on same-character
matches, or use `--first`, `--second` and `--winner` to narrow the matrix.
`--retry-report` repeats failed or missing cases in a separate report.

The replay executable additionally accepts `--arena CURSOR`, `--split` for
a three-round match and `--rematch` to start another match with different
fighters. The `versus` CTest label includes a three-round rematch, natural
victory in arena 12, and a second-port throw regression.

The same special-command catalog and fighter-state checks can exercise
either port in a local two-player match:

```powershell
python tools/probe_movesets.py --exe build/hard_battle_move_probe.exe --rom $hardBattleRom --out build/versus-p1-specials.json --specials --versus-port 0
python tools/probe_movesets.py --exe build/hard_battle_move_probe.exe --rom $hardBattleRom --out build/versus-p2-specials.json --specials --versus-port 1
```

The tests use the original controller and scene paths. They share the
Versus selection helper in `tests/hard_battle_versus_session.h`.

## Team Challenge replays

Select Team Challenge from the USA title menu. Each player selects five
portraits with their own controller and confirms each pick with Start.
The game allocates a portrait to only one team. B cancels the last pick,
and Start confirms a completed team. The five selected pairs fight in
order, with best-of-three rounds and automatically selected arenas.
Press Start at the team results screen to return to the title.

```powershell
python tools/replay_team.py --exe build/hard_battle_team_replay.exe --rom $hardBattleRom --out build/team-roster.json --natural
python tools/replay_team.py --exe build/hard_battle_team_replay.exe --rom $hardBattleRom --out build/team-scores.json --suite scores --split
```

The roster matrix constructs disjoint teams so that every legal ordered
pair of the twelve portraits is exercised with both winners. The
input-driven run completes 60 challenges, 300 matches and 600 rounds.
The score matrix forces round results in the test harness and checks all
32 possible sequences of five match winners, including split rounds. It
completes 32 challenges, 160 matches and 480 rounds. Both tests verify the
individual results, total score and return to the main menu.

Use the replay executable directly to choose two specific teams and a
five-bit winner mask. Bit 0 corresponds to the first matchup, with 0 for
player one and 1 for player two. The `--cancel` option tests duplicate-pick
resolution and cancellation, and `--draw` verifies that a simulated
simultaneous KO restarts the same matchup without advancing the score.
`--retry-report` repeats failed or missing matrix cases.

```powershell
build/hard_battle_team_replay.exe $hardBattleRom 0,3,5,8,10 1,2,6,9,11 21 --split --cancel --draw
```

The moveset coordinator can also exercise either controller in the first
match of Team Challenge:

```powershell
python tools/probe_movesets.py --exe build/hard_battle_move_probe.exe --rom $hardBattleRom --out build/team-p1-specials.json --team-port 0 --specials
python tools/probe_movesets.py --exe build/hard_battle_move_probe.exe --rom $hardBattleRom --out build/team-p2-extra.json --team-port 1 --cursor 10 --cursor 11
```

The ten regular portraits retain all 61 observed special-command state
checks on both ports. The two additional portraits each run 95 general
and exploratory input sequences on each port. Those extra inputs record
reached states and execution stops; identifying every special move and
validating its exact damage and timing remain further coverage work.
The `team` CTest label includes natural combat, split rounds, a draw,
selection cancellation and an extra-portrait command regression.
