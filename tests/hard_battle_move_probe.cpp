#include "hard_battle_replay_session.h"
#include "hard_battle_rom.h"
#include "hard_battle_versus_session.h"
#include "hard_battle_team_session.h"

#include <memory>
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
    power_release_down, power_release_forward, power_release_back, distant_forward,
    diagonal_down_forward, diagonal_down_back, diagonal_double_forward, diagonal_double_back, rapid_near,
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
    unsigned duration = 0;
    unsigned roster = 0;
    uint16_t charge_modifier = 0;
    unsigned versus_opponent = 0;
};

// Portrait-index masks keep the documented commands independent of the
// cartridge's internal fighter IDs.
constexpr unsigned ranmas = (1 << 0) | (1 << 1);
constexpr unsigned akane = 1 << 2;
constexpr unsigned shampoo = 1 << 3;
constexpr unsigned mousse = 1 << 4;
constexpr unsigned ukyo = 1 << 5;
constexpr unsigned genma = 1 << 6;
constexpr unsigned gosunkugi = 1 << 7;
constexpr unsigned king = 1 << 8;
constexpr unsigned ryoga = 1 << 9;
constexpr unsigned all_fighters = (1 << 10) - 1;

std::vector<Scenario> special_scenarios() {
    std::vector<Scenario> cases;
    const auto charge = [&](std::string_view direction, Context context, unsigned roster) {
        for (unsigned frames : {60u, 90u, 120u, 180u}) {
            cases.push_back({"special-release-" + std::string(direction) + "-" +
                             std::to_string(frames), context, JOYPAD_B, frames, roster});
        }
        cases.push_back({"special-release-" + std::string(direction) + "-guarded",
                         context, JOYPAD_B, 120, roster, JOYPAD_L});
    };
    charge("down", Context::power_release_down, ranmas | ukyo | ryoga);
    charge("forward", Context::power_release_forward, all_fighters);
    charge("back", Context::power_release_back, all_fighters);
    cases.push_back({"special-distant-forward", Context::distant_forward, JOYPAD_B, 0,
                     akane | mousse | ukyo | ryoga});
    cases.push_back({"special-both", Context::far, JOYPAD_Y | JOYPAD_B, 0,
                     ranmas | akane | shampoo | gosunkugi | ryoga});
    cases.push_back({"special-close-both", Context::near, JOYPAD_Y | JOYPAD_B, 0, genma, 0, 7});
    for (const auto &attack : attacks) {
        if (attack.buttons != (JOYPAD_Y | JOYPAD_B)) {
            cases.push_back({"special-rapid-" + std::string(attack.name), Context::rapid,
                             attack.buttons, 40, ranmas | mousse | genma});
            cases.push_back({"special-rapid-" + std::string(attack.name) + "-near", Context::rapid_near,
                             attack.buttons, 40, ranmas | mousse | genma, 0, 7});
        }
    }
    for (unsigned delay : {8u, 20u}) {
        const auto suffix = "-" + std::to_string(delay);
        cases.push_back({"special-air-down-forward" + suffix, Context::diagonal_down_forward,
                         JOYPAD_B, delay, ranmas | shampoo | mousse | ryoga});
        cases.push_back({"special-air-down-back" + suffix, Context::diagonal_down_back,
                         JOYPAD_B, delay, ranmas | shampoo | mousse | king | ryoga});
        cases.push_back({"special-air-down-neutral" + suffix, Context::jump_down,
                         JOYPAD_B, delay, mousse});
        cases.push_back({"special-double-forward" + suffix, Context::diagonal_double_forward,
                         JOYPAD_X, delay, ranmas | shampoo});
        cases.push_back({"special-double-back" + suffix, Context::diagonal_double_back,
                         JOYPAD_X, delay, ranmas | shampoo});
    }
    return cases;
}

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

uint16_t forward(const Cpu65816 &cpu, unsigned port) {
    const bool player_on_left = word(cpu, player_x) <= word(cpu, opponent_x);
    return player_on_left == (port == 0) ? JOYPAD_RIGHT : JOYPAD_LEFT;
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
        return {{1, JOYPAD_X}, {test.duration ? test.duration : 8, 0},
                {1, combine(JOYPAD_DOWN, attack)}, {80, 0}};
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
    case Context::rapid:
    case Context::rapid_near: {
        std::vector<InputSpan> steps;
        for (unsigned tap = 0; tap < (test.duration ? test.duration : 16); ++tap) {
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
    case Context::power_release_down:
    case Context::power_release_forward:
    case Context::power_release_back: {
        const uint16_t direction = test.context == Context::power_release_down ? JOYPAD_DOWN :
            test.context == Context::power_release_forward ? toward : away;
        return {{test.duration, combine(JOYPAD_B, test.charge_modifier)}, {1, direction}, {120, 0}};
    }
    case Context::distant_forward:
        return {{1, combine(toward, JOYPAD_B)}, {90, 0}};
    case Context::diagonal_down_forward:
    case Context::diagonal_down_back:
    case Context::diagonal_double_forward:
    case Context::diagonal_double_back: {
        const bool backwards = test.context == Context::diagonal_down_back ||
            test.context == Context::diagonal_double_back;
        const bool double_jump = test.context == Context::diagonal_double_forward ||
            test.context == Context::diagonal_double_back;
        const uint16_t direction = backwards ? away : toward;
        const uint16_t followup = double_jump ? combine(direction, JOYPAD_X) :
            combine(JOYPAD_DOWN, JOYPAD_B);
        return {{1, combine(direction, JOYPAD_X)}, {test.duration, direction}, {1, followup}, {90, 0}};
    }
    }
    return {};
}

struct Coverage {
    std::set<uint16_t> player_states;
    std::set<uint16_t> opponent_states;
    std::set<uint16_t> command_states;
    bool command_started = false;
    unsigned port = 0;
    unsigned frames = 0;
    unsigned minimum_distance = 0xFFFF;

    void observe(const Cpu65816 &cpu) {
        const auto controlled = word(cpu, port == 0 ? player_state : opponent_state);
        const auto other = word(cpu, port == 0 ? opponent_state : player_state);
        player_states.insert(controlled);
        opponent_states.insert(other);
        if (command_started) {
            command_states.insert(controlled);
        }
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
        print_states("command_states", command_states);
        std::cout << std::endl;
    }
};

enum class MatchMode { story, versus, team };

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

bool enter_probe_match(Replay &replay, unsigned portrait, MatchMode mode, unsigned port,
                       unsigned neutral_portrait) {
    if (mode == MatchMode::story) {
        replay.character = portrait;
        return enter_first_match(replay);
    }
    if (mode == MatchMode::team && neutral_portrait == portrait) {
        neutral_portrait = (portrait + 1) % hard_battle_team::roster_size;
    }
    replay.character = port == 0 ? portrait : neutral_portrait;
    const unsigned second = port == 1 ? portrait : neutral_portrait;
    if (mode == MatchMode::team) {
        using namespace hard_battle_team;
        Team first_team{}, second_team{};
        first_team[0] = replay.character;
        second_team[0] = second;
        unsigned candidate = 0;
        for (unsigned index = 1; index < team_size; ++index) {
            for (auto *team : {&first_team, &second_team}) {
                while (candidate == replay.character || candidate == second) {
                    ++candidate;
                }
                (*team)[index] = candidate++;
            }
        }
        return select_teams(replay, first_team, second_team, false) &&
               wait_until(replay, 1800, round_ready) &&
               fighter_id(replay.cpu, player_id) == team_character_ids[first_team[0]] &&
               fighter_id(replay.cpu, opponent_id) == team_character_ids[second_team[0]];
    }
    return hard_battle_versus::enter_versus(replay) &&
           hard_battle_versus::select_fighters(replay, second, 1);
}

enum class ProbeResult { complete, runtime_stop, round_ended, setup_stop };

ProbeResult advance_probe(Replay &replay, Coverage &coverage, InputSpan input, uint16_t other_input = 0) {
    for (unsigned frame = 0; frame < input.frames; ++frame) {
        if (!replay.advance(1, coverage.port == 0 ? input.buttons : other_input,
                            coverage.port == 1 ? input.buttons : other_input)) {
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

ProbeResult run_probe(Replay &replay, Coverage &coverage, const Scenario &test,
                      unsigned portrait, MatchMode mode) {
    if (!enter_probe_match(replay, portrait, mode, coverage.port, test.versus_opponent)) {
        return replay.result == BOOT_FRAME ? ProbeResult::setup_stop : ProbeResult::runtime_stop;
    }
    coverage.observe(replay.cpu);
    std::cout << "setup distance=" << separation(replay.cpu) << std::endl;
    if (test.context == Context::near || test.context == Context::forward ||
        test.context == Context::retreat || test.context == Context::rapid_near) {
        const unsigned close_distance = test.roster && test.context == Context::near ? 40 : 64;
        const bool mutual_approach = mode != MatchMode::story && test.roster && test.context == Context::near;
        const auto other_direction = [&](uint16_t direction) -> uint16_t {
            if (!mutual_approach) {
                return 0;
            }
            return direction == JOYPAD_LEFT ? JOYPAD_RIGHT : JOYPAD_LEFT;
        };
        const unsigned starting_distance = separation(replay.cpu);
        unsigned nearest = starting_distance;
        size_t nearest_frame = 0;
        std::vector<uint16_t> approach;
        for (unsigned frame = 0; frame < 120 && separation(replay.cpu) > close_distance; ++frame) {
            approach.push_back(forward(replay.cpu, coverage.port));
            const auto result = advance_probe(replay, coverage, {1, approach.back()},
                                              other_direction(approach.back()));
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
            if (!replay.boot(rom) || !enter_probe_match(replay, portrait, mode, coverage.port, test.versus_opponent)) {
                return replay.result == BOOT_FRAME ? ProbeResult::setup_stop : ProbeResult::runtime_stop;
            }
            coverage.observe(replay.cpu);
            for (size_t frame = 0; frame < nearest_frame; ++frame) {
                const auto result = advance_probe(replay, coverage, {1, approach[frame]},
                                                  other_direction(approach[frame]));
                if (result != ProbeResult::complete) {
                    return result;
                }
            }
            if (separation(replay.cpu) != nearest) {
                return ProbeResult::setup_stop;
            }
        } else {
            const auto direction = forward(replay.cpu, coverage.port);
            if (const auto result = advance_probe(replay, coverage, {8, direction}, other_direction(direction));
                result != ProbeResult::complete) {
                return result;
            }
        }
        if (const auto result = advance_probe(replay, coverage, {1, 0}); result != ProbeResult::complete) {
            return result;
        }
    }
    coverage.command_started = true;
    const auto plan = inputs(test, forward(replay.cpu, coverage.port));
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
    auto cases = scenarios();
    if (argc == 2 && std::string_view(argv[1]) == "--list-scenarios") {
        for (const auto &test : cases) {
            std::cout << test.name << '\n';
        }
        return 0;
    }
    const auto specials = special_scenarios();
    auto extra = specials;
    constexpr unsigned bonus_portraits = (1u << 10) | (1u << 11);
    for (auto &scenario : extra) {
        scenario.name.replace(0, std::string_view("special-").size(), "extra-");
        scenario.roster = bonus_portraits;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--list-team-scenarios") {
        for (unsigned cursor = 0; cursor < hard_battle_team::roster_size; ++cursor) {
            for (const auto &test : cases) {
                std::cout << cursor << ' ' << test.name << '\n';
            }
            if (bonus_portraits & (1u << cursor)) {
                for (const auto &test : extra) {
                    std::cout << cursor << ' ' << test.name << '\n';
                }
            }
        }
        return 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--list-special-scenarios") {
        for (unsigned cursor = 0; cursor < std::size(character_ids); ++cursor) {
            for (const auto &test : specials) {
                if (test.roster & (1u << cursor)) {
                    std::cout << cursor << ' ' << test.name << '\n';
                }
            }
        }
        return 0;
    }
    cases.insert(cases.end(), specials.begin(), specials.end());
    cases.insert(cases.end(), extra.begin(), extra.end());
    if (argc != 4 && argc != 6) {
        std::cerr << "Expected a ROM path, portrait index, scenario name and optional "
                     "--versus-port 0|1 or --team-port 0|1.\n";
        return 2;
    }
    const auto storage = std::make_unique<Replay>();
    auto &replay = *storage;
    unsigned portrait = 0;
    MatchMode mode = MatchMode::story;
    unsigned port_index = 0;
    if (argc == 6) {
        const std::string_view port = argv[5];
        const std::string_view mode_flag = argv[4];
        if ((mode_flag != "--versus-port" && mode_flag != "--team-port") ||
            (port != "0" && port != "1")) {
            return 2;
        }
        mode = mode_flag == "--team-port" ? MatchMode::team : MatchMode::versus;
        port_index = port[0] - '0';
    }
    const std::string_view cursor = argv[2];
    const auto parsed = std::from_chars(cursor.data(), cursor.data() + cursor.size(), portrait);
    const auto scenario = std::ranges::find(cases, argv[3], &Scenario::name);
    if (parsed.ec != std::errc{} || parsed.ptr != cursor.data() + cursor.size() ||
        portrait >= (mode == MatchMode::team ? hard_battle_team::roster_size : std::size(character_ids)) ||
        scenario == cases.end() ||
        (scenario->roster && !(scenario->roster & (1u << portrait)))) {
        std::cerr << "Invalid portrait index or scenario name.\n";
        return 2;
    }
    const auto rom = load_hard_battle_rom(argv[1]);
    if (rom.empty()) {
        std::cerr << "Unable to read or verify the local ROM.\n";
        return 2;
    }
    Coverage coverage;
    coverage.port = port_index;
    std::cout << "probe-mode port=" << coverage.port << " portrait=" << portrait
              << " versus=" << (mode == MatchMode::versus) << " team=" << (mode == MatchMode::team) << '\n';
    const auto result = replay.boot(rom) ? run_probe(replay, coverage, *scenario, portrait, mode) :
        ProbeResult::runtime_stop;
    coverage.report("coverage");
    replay.report(status(result));
    return result == ProbeResult::complete ? 0 : 1;
}
