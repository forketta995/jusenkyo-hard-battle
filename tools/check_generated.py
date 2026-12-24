"""Verify that the generated boot program matches the recorded golden hash.

Regenerates ``reset.c`` from the configured ROM and compares its SHA-256
against ``generated_sha256`` in the edition's ``rom.toml``. Exits 0 on match,
1 on mismatch or missing configuration.

Usage:
    python tools/check_generated.py --edition hard_battle_usa [--rom <path>]

The ROM path defaults to the configured ``hard_battle_rom_path.txt`` next to
the executable, matching ``recompile_65816.py``'s expectations. The lifter is
invoked as a subprocess with the same arguments the CMake build uses
(see ``cmake/SnesRecompilation.cmake``), so the generated output is identical.
"""

from __future__ import annotations

import argparse
import hashlib
import subprocess
import sys
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LIFTER = ROOT / "tools" / "recompile_65816.py"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--edition", required=True, help="Edition directory under config/ (e.g. hard_battle_usa)")
    parser.add_argument("--rom", type=Path, help="Path to the ROM (defaults to hard_battle_rom_path.txt)")
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build", help="Build directory containing src/generated/")
    args = parser.parse_args()

    config_path = ROOT / "config" / args.edition / "rom.toml"
    if not config_path.is_file():
        parser.exit(1, f"Config not found: {config_path}\n")

    config = tomllib.loads(config_path.read_text(encoding="utf-8"))
    expected = config.get("generated_sha256")
    if not isinstance(expected, str):
        parser.exit(1, "generated_sha256 is missing from the edition config.\n")

    rom_path = args.rom
    if rom_path is None:
        rom_path = ROOT / "hard_battle_rom_path.txt"
    if not rom_path.is_file():
        parser.exit(1, f"ROM not found: {rom_path}\n")

    # Regenerate into a temp file so the build tree is not disturbed.
    temp_output = args.build_dir / "src" / "generated" / args.edition / "reset_check.c"
    temp_output.parent.mkdir(parents=True, exist_ok=True)

    # Same invocation as cmake/SnesRecompilation.cmake.
    command = [
        sys.executable, str(LIFTER),
        "--config", str(config_path),
        "--rom", str(rom_path),
        "--build-dir", str(args.build_dir),
        "--output", str(temp_output),
    ]
    result = subprocess.run(command, capture_output=True, text=True)
    if result.returncode != 0:
        parser.exit(1, f"Generation failed:\n{result.stderr}")

    if not temp_output.is_file():
        parser.exit(1, f"Generated file not found: {temp_output}\n")

    digest = hashlib.sha256(temp_output.read_bytes()).hexdigest()
    if digest != expected:
        parser.exit(1, f"Hash mismatch: expected {expected}, got {digest}\n")

    print(f"OK: {temp_output} matches {expected}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())