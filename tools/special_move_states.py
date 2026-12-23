"""USA revision 0 fighter state observations for documented input commands.

These are cartridge WRAM state identifiers observed during input replays.
Use one successful activation across timing variants as a coverage milestone.
An opponent can interrupt an individual attempt before the state is reached.
"""

# Entries follow the portrait order from replay_roster.CHARACTERS.
# A zero denotes a command absent from that character's documented moveset.
STATE_IDS = {
    "release-down":     (0x9339, 0x8D2D, 0,      0,      0,      0x99BF, 0,      0,      0,      0xB191),
    "release-forward":  (0x9447, 0x8E3B, 0xB75B, 0xAB8D, 0x9FE3, 0x99F7, 0xBD15, 0xA5B3, 0xC2B5, 0xB159),
    "release-back":     (0x9447, 0x8E3B, 0xB75B, 0xAB8D, 0x9FE3, 0x99F7, 0xBD15, 0xA5B3, 0xC2B5, 0xB159),
    "distant-forward":  (0,      0,      0xB683, 0,      0x9ED9, 0x98F9, 0,      0,      0,      0xB05D),
    "both":             (0x9459, 0x8E4D, 0xB749, 0xABC3, 0,      0,      0,      0xA589, 0,      0xB147),
    "close-both":       (0,      0,      0,      0,      0,      0,      0xBD4B, 0,      0,      0),
    "rapid-normal":     (0x946B, 0x8E5F, 0,      0,      0x9FBF, 0,      0xBCF1, 0,      0,      0),
    "rapid-power":      (0x947D, 0x8E71, 0,      0,      0x9FD1, 0,      0xBD03, 0,      0,      0),
    "air-down-forward": (0x93C9, 0x8DBD, 0,      0xAB21, 0x9F57, 0,      0,      0,      0,      0xB0DB),
    "air-down-back":    (0x93DB, 0x8DCF, 0,      0xAB33, 0x9F57, 0,      0,      0,      0xC299, 0xB0ED),
    "air-down-neutral": (0,      0,      0,      0,      0x9F57, 0,      0,      0,      0,      0),
    "double-forward":   (0x92A1, 0x8C7D, 0,      0xAA05, 0,      0,      0,      0,      0,      0),
    "double-back":      (0x92AD, 0x8C89, 0,      0xAA11, 0,      0,      0,      0,      0,      0),
}


def command_state(cursor, scenario):
    name = scenario.removeprefix("special-")
    for command, states in STATE_IDS.items():
        if name == command or name.startswith(command + "-"):
            return command, states[cursor]
    raise ValueError(f"Unknown special command: {scenario}")


def summarize_activations(results):
    commands = {}
    for case in results:
        if not case["scenario"].startswith("special-"):
            continue
        command, state = command_state(case["cursor"], case["scenario"])
        if not state:
            raise ValueError(f"Missing state observation: {case['character']} {command}")
        expected = hex(state)
        key = (case["cursor"], command)
        group = commands.setdefault(key, {
            "character": case["character"], "command": command, "expected_state": expected,
            "attempts": 0, "observed_in": [],
        })
        group["attempts"] += 1
        coverage = next((event for event in case.get("events", []) if event["status"] == "coverage"), {})
        if expected in coverage.get("command_states", "").split(","):
            group["observed_in"].append(case["scenario"])
    return list(commands.values())
