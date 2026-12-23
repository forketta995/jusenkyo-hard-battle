# Hard Battle v0.5.0

Proposed tag `v0.5.0` and title **Jusenkyo Hard Battle v0.5.0 — Team Challenge**.

## Release notes

- Team Challenge is playable in the USA edition, with twelve selectable
  portraits, five-fighter teams, automatic arena selection, best-of-three
  matches, draws, selection cancellation, team scores and return to the title.
- Automated input-driven replays complete 60 challenges, 300 matches and
  600 rounds across all 132 legal ordered character matchups, with both winners.
- The score matrix verifies all 32 possible match-outcome sequences, including
  160 matches and 480 rounds with forced test results.
- Team Challenge combat probes complete 366 documented special-command
  scenarios and 380 exploratory input scenarios for the two extra portraits
  across both controllers.
- The USA 1P, 2P Versus, Team Challenge and Options milestones are complete.
  Detailed combat accuracy and physical gamepad validation remain in
  development. European ROM support is pending.
- Japan revision 0 remains experimental with coverage through the first
  match, pause, Continue and rematch. The USA preview can load the Japanese
  title graphic from a second local ROM.
- See the README for progress on other modes and editions. Build the preview
  locally with your own ROM using the tools for your platform. Linux and
  macOS support remains experimental.

## Package and verify

From the repository root, build a source ZIP and write its checksum.

```powershell
$archive = 'dist/jusenkyo-hard-battle-builder-v0.5.0-windows.zip'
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
