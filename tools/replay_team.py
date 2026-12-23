"""Replay Team Challenge using local ROM inputs and report team and match coverage."""

import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor, as_completed
import json
from pathlib import Path

from replay_roster import run_replay_process


ROSTER_SIZE = 12
TEAM_SIZE = 5


def roster_cases():
    # The original selection excludes portraits already picked by either team.
    # Pack uncovered ordered pairs into legal, disjoint five-fighter teams.
    all_pairs = {(first, second) for first in range(ROSTER_SIZE)
                 for second in range(ROSTER_SIZE) if first != second}
    remaining = set(all_pairs)
    while remaining:
        used = set()
        pairs = []
        for _ in range(TEAM_SIZE):
            available = {pair for pair in remaining if not used.intersection(pair)}
            if not available:
                available = {pair for pair in all_pairs if not used.intersection(pair)}
            first, second = min(available)
            pairs.append((first, second))
            used.update((first, second))
            remaining.discard((first, second))
        first, second = map(tuple, zip(*pairs))
        for winners in (0, (1 << TEAM_SIZE) - 1):
            yield first, second, winners


def score_cases():
    first = (0, 3, 5, 8, 10)
    second = (1, 2, 6, 9, 11)
    for winners in range(1 << TEAM_SIZE):
        yield first, second, winners


def case_key(case):
    return tuple(case["first"]), tuple(case["second"]), case["winners"]


def run_case(executable, rom, key, natural, split, cancel, timeout):
    first, second, winners = key
    command = [str(executable), str(rom), ",".join(map(str, first)), ",".join(map(str, second)), str(winners)]
    for enabled, flag in ((natural, "--natural"), (split, "--split"), (cancel, "--cancel")):
        if enabled:
            command.append(flag)
    return {"first": first, "second": second, "winners": winners, "natural": natural,
            "split": split, "cancel": cancel, "command": command,
            **run_replay_process(command, timeout)}


def save_report(path, results, total, suite):
    ordered = sorted(results, key=case_key)
    failures = Counter()
    pair_winners = set()
    stages = set()
    completed_matches = 0
    completed_rounds = 0
    for case in ordered:
        if case["status"] != "complete":
            last = case["events"][-1] if case.get("events") else {}
            failures[(case["status"], last.get("pc", "?"), last.get("last", "?"))] += 1
            continue
        completed_rounds += int(case["events"][-1]["rounds"])
        for event in case["events"]:
            if event["status"] == "team-match":
                stages.add(int(event["stage"]))
            elif event["status"] == "team-match-complete":
                index = int(event["index"])
                pair_winners.add((case["first"][index], case["second"][index], int(event["winner"])))
                completed_matches += 1
    summary = {
        "suite": suite, "total": total, "finished": len(results),
        "counts": dict(Counter(case["status"] for case in results)),
        "completed_matches": completed_matches, "completed_rounds": completed_rounds,
        "ordered_pairs": len({(first, second) for first, second, _ in pair_winners}),
        "pair_winners": len(pair_winners), "stages": sorted(stages),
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
    parser.add_argument("--suite", choices=("roster", "scores"), default="roster")
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--timeout", type=int, default=90)
    parser.add_argument("--natural", action="store_true")
    parser.add_argument("--split", action="store_true")
    parser.add_argument("--cancel", action="store_true")
    parser.add_argument("--retry-report", type=Path)
    args = parser.parse_args()
    if args.jobs < 1 or args.timeout < 1:
        parser.error("--jobs and --timeout must be positive.")
    keys = list(roster_cases() if args.suite == "roster" else score_cases())
    total = len(keys)
    results = []
    if args.retry_report:
        previous = json.loads(args.retry_report.read_text(encoding="utf-8"))
        results = [case for case in previous["cases"]
                   if case_key(case) in keys and case["natural"] == args.natural and
                   case["split"] == args.split and case["cancel"] == args.cancel and
                   case["status"] == "complete" and case.get("returncode") == 0]
        completed = {case_key(case) for case in results}
        keys = [key for key in keys if key not in completed]
    with ThreadPoolExecutor(max_workers=args.jobs) as executor:
        pending = [executor.submit(run_case, args.exe.absolute(), args.rom.absolute(), key,
                                   args.natural, args.split, args.cancel, args.timeout) for key in keys]
        for future in as_completed(pending):
            results.append(future.result())
            if len(results) % 10 == 0:
                save_report(args.out, results, total, args.suite)
    summary = save_report(args.out, results, total, args.suite)
    print(f"Finished {summary['finished']}/{total} challenges: {summary['counts']}")
    print(f"Completed matches {summary['completed_matches']}, rounds {summary['completed_rounds']}, "
          f"pairings {summary['ordered_pairs']}, pair/winner combinations {summary['pair_winners']}")
    for failure in summary["failures"]:
        print(f"{failure['status']} {failure['pc']} after {failure['last']}: {failure['count']} challenges")
    return int(any(case["status"] != "complete" for case in results))


if __name__ == "__main__":
    raise SystemExit(main())
