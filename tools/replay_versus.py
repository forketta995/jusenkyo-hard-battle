"""Replay local Versus matches with independent controls and collect execution stops."""

import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor, as_completed
import json
from pathlib import Path

from replay_roster import CHARACTERS, run_replay_process


def run_match(executable, rom, key, natural, timeout):
    first, second, winner = key
    command = [str(executable), str(rom), str(first), str(second), str(winner)]
    if natural:
        command.append("--natural")
    return {
        "first": first, "second": second, "winner": winner, "natural": natural,
        "fighters": [CHARACTERS[first], CHARACTERS[second]],
        **run_replay_process(command, timeout),
    }


def case_key(case):
    return case["first"], case["second"], case["winner"]


def save_report(path, results, total, natural):
    ordered = sorted(results, key=case_key)
    failures = Counter()
    arena_results = {}
    for case in ordered:
        arena = next((event for event in case.get("events", [])
                      if event["status"] == "arena-selected"), {})
        if "stage" in arena:
            arena_results.setdefault(arena["stage"], Counter())[case["status"]] += 1
        if case["status"] != "complete":
            last = case["events"][-1] if case.get("events") else {}
            failures[(case["status"], last.get("pc", "?"), last.get("last", "?"))] += 1
    summary = {
        "total": total, "finished": len(results), "natural": natural,
        "counts": dict(Counter(case["status"] for case in results)),
        "arena_results": {stage: dict(counts) for stage, counts in sorted(arena_results.items())},
        "failures": [{"status": status, "pc": pc, "last": block, "count": count}
                     for (status, pc, block), count in sorted(failures.items())],
    }
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_suffix(path.suffix + ".tmp")
    temporary.write_text(json.dumps({"summary": summary, "cases": ordered}, indent=2) + "\n",
                         encoding="utf-8")
    temporary.replace(path)
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", required=True, type=Path)
    parser.add_argument("--rom", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--timeout", type=int, default=60)
    parser.add_argument("--first", type=int, choices=range(len(CHARACTERS)), action="append")
    parser.add_argument("--second", type=int, choices=range(len(CHARACTERS)), action="append")
    parser.add_argument("--winner", type=int, choices=(0, 1), action="append")
    parser.add_argument("--mirror", action="store_true", help="Test same-character matches only.")
    parser.add_argument("--natural", action="store_true", help="Win using input only, without forcing a test result.")
    parser.add_argument("--retry-report", type=Path)
    args = parser.parse_args()
    if args.jobs < 1 or args.timeout < 1:
        parser.error("--jobs and --timeout must be positive.")
    first = args.first if args.first is not None else range(len(CHARACTERS))
    second = args.second if args.second is not None else range(len(CHARACTERS))
    winners = args.winner if args.winner is not None else (0, 1)
    keys = sorted({(p1, p2, winner) for p1 in first for p2 in second for winner in winners
                   if not args.mirror or p1 == p2})
    if not keys:
        parser.error("No matchups satisfy the selected portraits.")
    total = len(keys)
    results = []
    if args.retry_report:
        previous = json.loads(args.retry_report.read_text(encoding="utf-8"))
        results = [case for case in previous["cases"]
                   if case_key(case) in keys and case["natural"] == args.natural and
                   case["status"] == "complete" and case.get("returncode") == 0]
        completed = {case_key(case) for case in results}
        keys = [key for key in keys if key not in completed]
    with ThreadPoolExecutor(max_workers=args.jobs) as executor:
        pending = [executor.submit(run_match, args.exe.absolute(), args.rom.absolute(), key,
                                   args.natural, args.timeout) for key in keys]
        for future in as_completed(pending):
            results.append(future.result())
            if len(results) % 20 == 0:
                save_report(args.out, results, total, args.natural)
    summary = save_report(args.out, results, total, args.natural)
    print(f"Finished {summary['finished']}/{total} matches: {summary['counts']}")
    for failure in summary["failures"]:
        print(f"{failure['status']} {failure['pc']} after {failure['last']}: {failure['count']} matches")
    return int(any(case["status"] != "complete" for case in results))


if __name__ == "__main__":
    raise SystemExit(main())
