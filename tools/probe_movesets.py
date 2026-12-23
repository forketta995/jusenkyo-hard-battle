"""Exercise the local cartridge with isolated, reproducible combat-input scenarios."""

import argparse
from collections import Counter, defaultdict
from concurrent.futures import ThreadPoolExecutor, as_completed
import json
from pathlib import Path
import subprocess

from replay_roster import CHARACTERS, run_replay_process
from special_move_states import command_state, summarize_activations

TEAM_CHARACTERS = (*CHARACTERS, "Portrait 10", "Portrait 11")


def run_case(executable, rom, cursor, scenario, timeout, versus_port, team_port):
    command = [str(executable), str(rom), str(cursor), scenario]
    if versus_port is not None:
        command.extend(["--versus-port", str(versus_port)])
    if team_port is not None:
        command.extend(["--team-port", str(team_port)])
    return {"cursor": cursor, "character": TEAM_CHARACTERS[cursor], "scenario": scenario,
            "versus_port": versus_port, "team_port": team_port,
            "command": command, **run_replay_process(command, timeout)}


def summarize(results, total):
    states = defaultdict(set)
    opponent_states = defaultdict(set)
    counts = defaultdict(Counter)
    failures = defaultdict(list)
    for case in results:
        character = case["character"]
        counts[character][case["status"]] += 1
        coverage = next((event for event in case.get("events", []) if event["status"] == "coverage"), {})
        states[character].update(filter(None, coverage.get("player_states", "").split(",")))
        opponent_states[character].update(filter(None, coverage.get("opponent_states", "").split(",")))
        if case["status"] != "complete":
            last = case["events"][-1] if case.get("events") else {}
            kind = case["status"]
            signature = (kind, last.get("pc", "unknown"), last.get("last", "unknown"))
            if kind not in {"runtime-stop", "process-error", "timeout"}:
                # Setups and natural round endings are incomplete cases, not code faults.
                signature = (kind, "-", "-")
            failures[signature].append({
                "character": character, "scenario": case["scenario"], "command": case["command"],
                "frame": last.get("frame"), "input": last.get("input"),
                "player_state": last.get("player_state"), "opponent_state": last.get("opponent_state"),
            })
    summary = {
        "total": total,
        "finished": len(results),
        "counts": dict(Counter(case["status"] for case in results)),
        "characters": {character: {
            "counts": dict(counts[character]),
            "player_states": sorted(states[character]),
            "opponent_states": sorted(opponent_states[character]),
        } for character in TEAM_CHARACTERS if character in counts},
        "failures": [{"status": kind, "pc": pc, "last": block, "cases": cases}
                     for (kind, pc, block), cases in sorted(failures.items())],
    }
    activations = summarize_activations(results)
    if activations:
        summary["special_commands"] = {
            "observed": sum(bool(group["observed_in"]) for group in activations),
            "total": len(activations),
            "details": activations,
        }
    return summary


def save_report(destination, results, total):
    destination.parent.mkdir(parents=True, exist_ok=True)
    ordered = sorted(results, key=lambda case: (case["cursor"], case["scenario"]))
    report = {"summary": summarize(ordered, total), "cases": ordered}
    temporary = destination.with_suffix(destination.suffix + ".tmp")
    temporary.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    temporary.replace(destination)
    return report["summary"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", required=True, type=Path)
    parser.add_argument("--rom", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--timeout", type=int, default=30)
    parser.add_argument("--cursor", type=int, choices=range(len(TEAM_CHARACTERS)), action="append")
    parser.add_argument("--scenario", action="append")
    parser.add_argument("--specials", action="store_true", help="Run the documented character-specific commands.")
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--versus-port", type=int, choices=(0, 1),
                        help="Exercise commands in a local Versus match on the selected SNES port.")
    modes.add_argument("--team-port", type=int, choices=(0, 1),
                       help="Exercise commands in Team Challenge, including the two extra portraits.")
    parser.add_argument("--retry-report", type=Path, help="Repeat incomplete cases from an earlier JSON report.")
    args = parser.parse_args()
    if args.jobs < 1 or args.timeout < 1:
        parser.error("--jobs and --timeout must be positive")
    executable = args.exe.absolute()
    rom = args.rom.absolute()
    listing = "--list-special-scenarios" if args.specials else (
        "--list-team-scenarios" if args.team_port is not None else "--list-scenarios")
    lines = subprocess.run([str(executable), listing], check=True,
                           capture_output=True, text=True).stdout.splitlines()
    if args.specials or args.team_port is not None:
        catalog = [(int(cursor), name) for cursor, name in (line.split() for line in lines)]
    else:
        catalog = [(cursor, name) for cursor in range(len(CHARACTERS)) for name in lines]
    available = sorted({scenario for _, scenario in catalog})
    selected = args.scenario or available
    unknown = sorted(set(selected) - set(available))
    if unknown:
        parser.error(f"Unknown scenarios: {', '.join(unknown)}")
    roster = TEAM_CHARACTERS if args.team_port is not None else CHARACTERS
    cursors = args.cursor if args.cursor is not None else range(len(roster))
    if any(cursor >= len(roster) for cursor in cursors):
        parser.error("The selected portrait requires Team Challenge.")
    cases = [(cursor, scenario) for cursor, scenario in catalog
             if cursor in cursors and scenario in selected]
    if not cases:
        parser.error("No scenarios match the selected portraits and commands.")
    results = []
    if args.retry_report:
        previous = json.loads(args.retry_report.read_text(encoding="utf-8"))
        selected_keys = set(cases)
        prior_cases = {(case["cursor"], case["scenario"]): case for case in previous["cases"]
                       if (case["cursor"], case["scenario"]) in selected_keys and
                       case.get("versus_port") == args.versus_port and
                       case.get("team_port") == args.team_port}
        unobserved = {(group["character"], group["command"])
                      for group in summarize_activations(prior_cases.values()) if not group["observed_in"]}
        if args.specials and unobserved:
            for key in list(prior_cases):
                cursor, scenario = key
                command, _ = command_state(cursor, scenario)
                if (CHARACTERS[cursor], command) in unobserved:
                    del prior_cases[key]
        cases = [key for key in cases if key not in prior_cases or
                 prior_cases[key]["status"] != "complete" or prior_cases[key].get("returncode") != 0]
        retry_keys = set(cases)
        results = [case for key, case in prior_cases.items() if key not in retry_keys]
    total = len(results) + len(cases)
    with ThreadPoolExecutor(max_workers=args.jobs) as executor:
        pending = [executor.submit(run_case, executable, rom, cursor, scenario, args.timeout,
                                   args.versus_port, args.team_port)
                   for cursor, scenario in cases]
        for future in as_completed(pending):
            results.append(future.result())
            if len(results) % 25 == 0:
                save_report(args.out, results, total)
    summary = save_report(args.out, results, total)
    print(f"Finished {summary['finished']}/{summary['total']} cases: {summary['counts']}")
    for character, coverage in summary["characters"].items():
        print(f"{character}: {coverage['counts']}; {len(coverage['player_states'])} player states")
    for failure in summary["failures"]:
        print(f"{failure['status']} {failure['pc']} after {failure['last']}: {len(failure['cases'])} cases")
    activations = summary.get("special_commands")
    if activations:
        print(f"Command states observed: {activations['observed']}/{activations['total']}")
        for group in activations["details"]:
            if not group["observed_in"]:
                print(f"Unobserved: {group['character']} {group['command']} ({group['expected_state']})")
    return int(any(case["status"] != "complete" or case.get("returncode") != 0 for case in results)
               or bool(activations and activations["observed"] != activations["total"]))


if __name__ == "__main__":
    raise SystemExit(main())
