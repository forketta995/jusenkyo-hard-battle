# Hard Battle v0.4.0

Proposed tag `v0.4.0` and title **Jusenkyo Hard Battle v0.4.0 — Local 2P Versus**.

## Release notes

- Local 2P Versus is playable in the USA edition, with all ten selectable
  characters, all 13 arenas, independent character selection, pause and
  resume, round results and rematches.
- Two players can share a keyboard or use separate gamepads. The shared
  SNES input layer supports XInput on Windows and SDL3 on Linux and macOS.
- Automated input-driven replays complete 200 matches and 400 rounds across
  all 100 character matchups, with both possible winners.
- Combat tests cover 183 special-command scenarios per player and observe
  the associated fighter states for all 61 command combinations on each port.
- The full USA 1P roster and Options menu remain available.
- Team Challenge, detailed combat accuracy testing and physical gamepad
  validation remain in development. European ROM support is pending.
- Japan revision 0 remains experimental with coverage through the first
  match, pause, Continue and rematch. The USA preview can load the Japanese
  title graphic from a second local ROM.
- See the README for progress on other modes and editions. Build the preview
  locally with your own ROM using the tools for your platform. Linux and
  macOS support remains experimental.

## Package and verify

From the repository root, build a source ZIP and write its checksum.

```powershell
$archive = 'dist/jusenkyo-hard-battle-builder-v0.4.0-windows.zip'
python tools/package_builder.py --out $archive
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
$hash = (Get-FileHash -Algorithm SHA256 -LiteralPath $archive).Hash.ToLowerInvariant()
"$hash  $(Split-Path -Leaf $archive)" | Set-Content -Encoding ascii -LiteralPath "$archive.sha256"
```

Extract the ZIP to a fresh directory and follow the [local builder instructions](local-builder.md)
with each supported ROM. Run the tests from the checkout in separate USA and
Japan build directories. Set `RAMMA_HARD_BATTLE_TITLE_GRAPHIC_ROM` to the
Japan ROM on the USA test build to include the mixed-title test.

Attach the ZIP and its checksum to the GitHub release. The Hub looks for
`jusenkyo-hard-battle-builder-{tag}-windows.zip` and checks GitHub's asset
digest. The same source ZIP contains the builder for Windows, Linux and macOS.
Keep local ROMs, generated C, binaries, debugging tools and local paths out of
the release assets.
