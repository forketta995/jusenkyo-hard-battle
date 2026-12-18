"""Replay the USA roster in independent processes and collect the first stop per route."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import subprocess


CHARACTERS = (
    "Ranma", "Ranma-chan", "Akane", "Shampoo", "Mousse",
    "Ukyo", "Genma", "Gosunkugi", "King", "Ryoga",
)


def replay(executable, rom, cursor, route_only, full_scenes):
    command = [str(executable), str(rom), str(cursor)]
    if route_only:
        command.append("--route-only")
    if full_scenes:
        command.append("--full-scenes")
    try:
        result = subprocess.run(command, capture_output=True, text=True, timeout=120)
    except subprocess.TimeoutExpired as error:
        output = (error.stdout or b"").decode(errors="replace")
        return {"cursor": cursor, "status": "timeout", "log": output.splitlines()}
    lines = result.stdout.splitlines()
    events = []
    for line in lines:
        fields = line.split()
        if not fields or not all("=" in field for field in fields[1:]):
            continue
        events.append({"status": fields[0], **dict(field.split("=", 1) for field in fields[1:])})
    return {
        "cursor": cursor,
        "status": events[-1]["status"] if events else "process-error",
        "returncode": result.returncode,
        "events": events,
        "stderr": result.stderr,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", required=True, type=Path)
    parser.add_argument("--rom", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--cursor", type=int, choices=range(len(CHARACTERS)), action="append")
    parser.add_argument("--route-only", action="store_true")
    parser.add_argument("--full-scenes", action="store_true")
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error("--jobs must be positive")
    executable = args.exe.absolute()
    rom = args.rom.absolute()
    with ThreadPoolExecutor(max_workers=args.jobs) as executor:
        results = list(executor.map(
            lambda cursor: replay(executable, rom, cursor, args.route_only, args.full_scenes),
            args.cursor if args.cursor is not None else range(len(CHARACTERS)),
        ))
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")
    for result in results:
        last = result.get("events", [{}])[-1] if result.get("events") else {}
        print(f"{CHARACTERS[result['cursor']]}: {result['status']}; "
              f"player={last.get('player', '?')} matches={last.get('matches', '?')} "
              f"rounds={last.get('rounds', '?')} pc={last.get('pc', '?')}")
    return int(any(result["status"] != "complete" or result.get("returncode") != 0 for result in results))


if __name__ == "__main__":
    raise SystemExit(main())
