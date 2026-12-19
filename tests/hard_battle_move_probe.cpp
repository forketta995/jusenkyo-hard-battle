#include "hard_battle_replay_session.h"
#include "hard_battle_rom.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace hard_battle_replay;

enum class Context {
    far, near, forward, retreat, crouch, crouch_forward, crouch_back, jump, forward_jump, back_jump,
    double_jump, jump_down, jump_attack, motion, reverse_motion, charge, charge_up, dash, rapid, hold, guard,
};

struct ContextName {
    std::string_view name;
    Context context;
};

constexpr ContextName contexts[] = {
    {"far", Context::far}, {"near", Context::near}, {"forward", Context::forward},
    {"retreat", Context::retreat}, {"crouch", Context::crouch}, {"jump", Context::jump},
    {"crouch-forward", Context::crouch_forward}, {"crouch-back", Context::crouch_back},
    {"forward-jump", Context::forward_jump}, {"back-jump", Context::back_jump},
    {"double-jump", Context::double_jump}, {"jump-down", Context::jump_down},
    {"jump-attack", Context::jump_attack}, {"motion", Context::motion},
    {"reverse-motion", Context::reverse_motion}, {"charge", Context::charge},
    {"charge-up", Context::charge_up}, {"dash", Context::dash},
    {"rapid", Context::rapid}, {"hold", Context::hold},
    {"guard", Context::guard},
};

struct Attack {
    std::string_view name;
    uint16_t buttons;
};

constexpr Attack attacks[] = {{"normal", JOYPAD_Y}, {"power", JOYPAD_B}, {"both", JOYPAD_Y | JOYPAD_B}};

struct Scenario {
    std::string name;
    Context context;
    uint16_t attack;
};

std::vector<Scenario> scenarios() {
    std::vector<Scenario> cases;
    for (const auto &context : contexts) {
        for (const auto &attack : attacks) {
            cases.push_back({std::string(context.name) + "-" + std::string(attack.name), context.context, attack.buttons});
        }
    }
    return cases;
}

struct InputSpan {
    unsigned frames;
    uint16_t buttons;
};

constexpr unsigned player_x = 0x072E;
constexpr unsigned opponent_x = 0x0730;
constexpr unsigned player_state = 0x0D20;
constexpr unsigned opponent_state = 0x0D22;

unsigned separation(const Cpu65816 &cpu) {
    return static_cast<unsigned>(std::abs(static_cast<int>(word(cpu, player_x)) - word(cpu, opponent_x)));
}

uint16_t forward(const Cpu65816 &cpu) {
    return word(cpu, player_x) <= word(cpu, opponent_x) ? JOYPAD_RIGHT : JOYPAD_LEFT;
}

uint16_t combine(uint16_t first, uint16_t second) {
    return first | second;
}

std::vector<InputSpan> inputs(const Scenario &test, uint16_t toward) {
    const uint16_t away = toward == JOYPAD_RIGHT ? JOYPAD_LEFT : JOYPAD_RIGHT;
    const uint16_t attack = test.attack;
    switch (test.context) {
    case Context::far:
    case Context::near:
        return {{1, attack}, {60, 0}};
    case Context::forward:
        return {{1, combine(toward, attack)}, {60, 0}};
    case Context::retreat:
        return {{1, combine(away, attack)}, {60, 0}};
    case Context::crouch:
        return {{8, JOYPAD_DOWN}, {1, combine(JOYPAD_DOWN, attack)}, {60, 0}};
    case Context::crouch_forward:
    case Context::crouch_back: {
        const uint16_t direction = test.context == Context::crouch_forward ? toward : away;
        const uint16_t crouching = combine(JOYPAD_DOWN, direction);
        return {{8, crouching}, {1, combine(crouching, attack)}, {60, 0}};
    }
    case Context::jump:
        return {{1, JOYPAD_X}, {8, 0}, {1, attack}, {80, 0}};
    case Context::forward_jump:
    case Context::back_jump: {
        const uint16_t direction = test.context == Context::forward_jump ? toward : away;
        return {{1, combine(direction, JOYPAD_X)}, {8, direction},
                {1, combine(direction, attack)}, {80, 0}};
    }
    case Context::double_jump:
        return {{1, JOYPAD_X}, {10, 0}, {1, JOYPAD_X}, {5, 0}, {1, attack}, {80, 0}};
    case Context::jump_down:
        return {{1, JOYPAD_X}, {8, 0}, {1, combine(JOYPAD_DOWN, attack)}, {80, 0}};
    case Context::jump_attack:
        return {{1, combine(JOYPAD_X, attack)}, {80, 0}};
    case Context::motion:
        return {{4, JOYPAD_DOWN}, {4, combine(JOYPAD_DOWN, toward)},
                {1, combine(toward, attack)}, {60, 0}};
    case Context::reverse_motion:
        return {{4, JOYPAD_DOWN}, {4, combine(JOYPAD_DOWN, away)},
                {1, combine(away, attack)}, {60, 0}};
    case Context::charge:
        return {{60, away}, {1, combine(toward, attack)}, {60, 0}};
    case Context::charge_up:
        return {{60, JOYPAD_DOWN}, {1, combine(JOYPAD_UP, attack)}, {60, 0}};
    case Context::dash:
        return {{1, toward}, {1, 0}, {1, toward}, {1, combine(toward, attack)}, {60, 0}};
    case Context::rapid: {
        std::vector<InputSpan> steps;
        for (unsigned tap = 0; tap < 16; ++tap) {
            steps.push_back({1, attack});
            steps.push_back({2, 0});
        }
        steps.push_back({60, 0});
        return steps;
    }
    case Context::hold:
        return {{60, attack}, {60, 0}};
    case Context::guard:
        return {{20, JOYPAD_L | JOYPAD_R}, {1, attack}, {60, 0}};
    }
    return {};
}

struct Coverage {
    std::set<uint16_t> player_states;
    std::set<uint16_t> opponent_states;
    unsigned frames = 0;
    unsigned minimum_distance = 0xFFFF;

    void observe(const Cpu65816 &cpu) {
        player_states.insert(word(cpu, player_state));
        opponent_states.insert(word(cpu, opponent_state));
        minimum_distance = std::min(minimum_distance, separation(cpu));
        ++frames;
    }

    void report(std::string_view status) const {
        std::cout << status << " frames=" << frames << " minimum_distance=" << minimum_distance;
        const auto print_states = [](std::string_view label, const auto &states) {
            std::cout << ' ' << label << '=';
            const char *separator = "";
            for (const auto state : states) {
                std::cout << separator << "0x" << std::hex << state << std::dec;
                separator = ",";
            }
        };
        print_states("player_states", player_states);
        print_states("opponent_states", opponent_states);
        std::cout << std::endl;
    }
};

bool enter_first_match(Replay &replay) {
    if (!select_character(replay, false)) {
        return false;
    }
    for (unsigned frame = 0; frame < 760; ++frame) {
        const auto &cpu = replay.cpu;
        if (scene(cpu) == fight && word(cpu, player_health) == full_health &&
            word(cpu, opponent_health) == full_health) {
            return fighter_id(cpu, player_id) == character_ids[replay.character];
        }
        if (!replay.advance(1)) {
            return false;
        }
    }
    return false;
}

enum class ProbeResult { complete, runtime_stop, round_ended, setup_stop };

ProbeResult advance_probe(Replay &replay, Coverage &coverage, InputSpan input) {
    for (unsigned frame = 0; frame < input.frames; ++frame) {
        if (!replay.advance(1, input.buttons)) {
            return ProbeResult::runtime_stop;
        }
        coverage.observe(replay.cpu);
        if (scene(replay.cpu) != fight || word(replay.cpu, player_health) == 0 ||
            word(replay.cpu, opponent_health) == 0) {
            return ProbeResult::round_ended;
        }
    }
    return ProbeResult::complete;
}

ProbeResult run_probe(Replay &replay, Coverage &coverage, const Scenario &test) {
    if (!enter_first_match(replay)) {
        return replay.result == BOOT_FRAME ? ProbeResult::setup_stop : ProbeResult::runtime_stop;
    }
    coverage.observe(replay.cpu);
    std::cout << "setup distance=" << separation(replay.cpu) << std::endl;
    if (test.context == Context::near || test.context == Context::forward || test.context == Context::retreat) {
        constexpr unsigned close_distance = 64;
        const unsigned starting_distance = separation(replay.cpu);
        unsigned nearest = starting_distance;
        size_t nearest_frame = 0;
        std::vector<uint16_t> approach;
        for (unsigned frame = 0; frame < 120 && separation(replay.cpu) > close_distance; ++frame) {
            approach.push_back(forward(replay.cpu));
            const auto result = advance_probe(replay, coverage, {1, approach.back()});
            if (result != ProbeResult::complete) {
                return result;
            }
            if (separation(replay.cpu) < nearest) {
                nearest = separation(replay.cpu);
                nearest_frame = approach.size();
            }
        }
        if (separation(replay.cpu) > close_distance) {
            // Some opponents retreat or have larger collision bounds. Repeat
            // the approach up to its closest observed frame using normal input.
            if (nearest + 16 > starting_distance) {
                return ProbeResult::setup_stop;
            }
            const std::span<const uint8_t> rom{replay.cpu.rom, replay.cpu.rom_size};
            if (!replay.boot(rom) || !enter_first_match(replay)) {
                return replay.result == BOOT_FRAME ? ProbeResult::setup_stop : ProbeResult::runtime_stop;
            }
            coverage.observe(replay.cpu);
            for (size_t frame = 0; frame < nearest_frame; ++frame) {
                const auto result = advance_probe(replay, coverage, {1, approach[frame]});
                if (result != ProbeResult::complete) {
                    return result;
                }
            }
            if (separation(replay.cpu) != nearest) {
                return ProbeResult::setup_stop;
            }
        } else {
            if (const auto result = advance_probe(replay, coverage, {8, forward(replay.cpu)});
                result != ProbeResult::complete) {
                return result;
            }
        }
        if (const auto result = advance_probe(replay, coverage, {1, 0}); result != ProbeResult::complete) {
            return result;
        }
    }
    const auto plan = inputs(test, forward(replay.cpu));
    for (size_t step = 0; step < plan.size(); ++step) {
        const auto input = plan[step];
        std::cout << "input step=" << step << " frames=" << input.frames
                  << " mask=0x" << std::hex << input.buttons << std::dec
                  << " frame=" << replay.cpu.frame_count << " distance=" << separation(replay.cpu) << std::endl;
        const auto result = advance_probe(replay, coverage, input);
        if (result != ProbeResult::complete) {
            return result;
        }
    }
    return ProbeResult::complete;
}

std::string_view status(ProbeResult result) {
    switch (result) {
    case ProbeResult::complete: return "complete";
    case ProbeResult::runtime_stop: return "runtime-stop";
    case ProbeResult::round_ended: return "round-ended";
    case ProbeResult::setup_stop: return "setup-stop";
    }
    return "unknown";
}

} // namespace

int main(int argc, char **argv) {
    const auto cases = scenarios();
    if (argc == 2 && std::string_view(argv[1]) == "--list-scenarios") {
        for (const auto &test : cases) {
            std::cout << test.name << '\n';
        }
        return 0;
    }
    if (argc != 4) {
        std::cerr << "Expected a ROM path, portrait index, and scenario name.\n";
        return 2;
    }
    Replay replay;
    const std::string_view cursor = argv[2];
    const auto parsed = std::from_chars(cursor.data(), cursor.data() + cursor.size(), replay.character);
    const auto scenario = std::ranges::find(cases, argv[3], &Scenario::name);
    if (parsed.ec != std::errc{} || parsed.ptr != cursor.data() + cursor.size() ||
        replay.character >= std::size(character_ids) || scenario == cases.end()) {
        std::cerr << "Invalid portrait index or scenario name.\n";
        return 2;
    }
    const auto rom = load_hard_battle_rom(argv[1]);
    if (rom.empty()) {
        std::cerr << "Unable to read or verify the local ROM.\n";
        return 2;
    }
    Coverage coverage;
    const auto result = replay.boot(rom) ? run_probe(replay, coverage, *scenario) : ProbeResult::runtime_stop;
    coverage.report("coverage");
    replay.report(status(result));
    return result == ProbeResult::complete ? 0 : 1;
}
