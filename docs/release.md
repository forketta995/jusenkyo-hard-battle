# Hard Battle v0.2.0

Proposed tag `v0.2.0` and title **Jusenkyo Hard Battle v0.2.0**.

## Release notes

- The USA Options menu is playable, with three difficulty levels, four
  timer settings, Music and Voice previews, stereo/mono sound and custom
  controller assignments with Type A and Type B preset restoration.
- Keyboard controls now cover all six SNES action buttons. The SDL3 host
  also maps the corresponding face and shoulder buttons on gamepads.
- Automated replays verify the timer settings and a remapped jump in an
  actual fight, audio playback on both sound modes and all sample selections.
- The USA preview covers all ten matches in Ranma's 1P route through the
  credits and return to the title. Support for a physical second controller
  will accompany 2P gameplay.
- Japan revision 0 remains experimental with coverage through the first
  match, pause, Continue and rematch. The USA preview can load the Japanese
  title graphic from a second local ROM.
- See the README for progress on other modes and editions. Build the preview
  locally with your own ROM using the tools for your platform. Linux and
  macOS support remains experimental.

## Package and verify

From the repository root, build a source ZIP and write its checksum.

```powershell
$archive = 'dist/jusenkyo-hard-battle-builder-v0.2.0-windows.zip'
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
