# Hard Battle v0.3.0

Proposed tag `v0.3.0` and title **Jusenkyo Hard Battle v0.3.0 — Full USA 1P Roster**.

## Release notes

- All ten selectable characters in the USA edition now have a complete 1P
  route through ten matches, the ending, credits and return to the title.
- Automated story replays cover 100 match wins using forced round results.
  Combat probes exercise 630 general inputs and 175 special-command scenarios,
  with observed fighter states for 61 character-and-command combinations.
- Fixes cover missing combat, movement, projectile and story dispatch paths,
  including charged attacks by Mousse and Ukyo.
- The playable Options menu and existing audio and controller features from
  v0.2.0 remain available.
- Further natural combat testing, 2P Versus and Team Challenge gameplay
  remain in development.
- Japan revision 0 remains experimental with coverage through the first
  match, pause, Continue and rematch. The USA preview can load the Japanese
  title graphic from a second local ROM.
- See the README for progress on other modes and editions. Build the preview
  locally with your own ROM using the tools for your platform. Linux and
  macOS support remains experimental.

## Package and verify

From the repository root, build a source ZIP and write its checksum.

```powershell
$archive = 'dist/jusenkyo-hard-battle-builder-v0.3.0-windows.zip'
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
