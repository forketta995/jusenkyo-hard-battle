#include "hard_battle_local_match.h"
#include "hard_battle_team_session.h"
#include "hard_battle_rom.h"

#include <memory>
#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <string_view>

namespace {

using namespace hard_battle_local_match;
using namespace hard_battle_team;

constexpr unsigned team_result_offset = 0x1404;
constexpr unsigned team_result_table = 0x1406;
constexpr unsigned team_score = 0x1410;
constexpr unsigned first_round_score = 0x18FE;
constexpr unsigned second_round_score = 0x1900;
constexpr uint16_t results_scene = 0x7355;

bool parse_unsigned(std::string_view text, unsigned &value, unsigned maximum) {
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size() && value <= maximum;
}

bool parse_team(std::string_view text, Team &team) {
    for (unsigned index = 0; index < team.size(); ++index) {
        const auto delimiter = text.find(',');
        const auto field = text.substr(0, delimiter);
        if (!parse_unsigned(field, team[index], roster_size - 1) ||
            std::find(team.begin(), team.begin() + index, team[index]) != team.begin() + index ||
            (index + 1 < team.size()) != (delimiter != std::string_view::npos)) {
            return false;
        }
        if (delimiter != std::string_view::npos) {
            text.remove_prefix(delimiter + 1);
        }
    }
    return true;
}

bool verify_draw(Replay &replay) {
    auto &cpu = replay.cpu;
    const auto first = fighter_id(cpu, player_id);
    const auto second = fighter_id(cpu, opponent_id);
    const auto first_wins = word(cpu, first_round_score);
    const auto second_wins = word(cpu, second_round_score);
    const auto score = word(cpu, team_score);
    // Simulate a simultaneous KO in the replay only, then let the guest
    // resolve the draw and restart the same matchup.
    cpu.work_ram[player_health] = cpu.work_ram[player_health + 1] = 0;
    cpu.work_ram[opponent_health] = cpu.work_ram[opponent_health + 1] = 0;
    if (!wait_until(replay, 600, [](const auto &state) { return scene(state) != fight; }) ||
        !wait_until(replay, 1500, round_ready) ||
        fighter_id(cpu, player_id) != first || fighter_id(cpu, opponent_id) != second ||
        word(cpu, first_round_score) != first_wins ||
        word(cpu, second_round_score) != second_wins || word(cpu, team_score) != score) {
        replay.report("team-draw-stop");
        return false;
    }
    replay.report("team-draw");
    return true;
}

bool verify_team_matches(Replay &replay, const Team &first, const Team &second,
                         unsigned winners, bool split, bool natural, bool draw) {
    for (unsigned match = 0; match < team_size; ++match) {
        const unsigned winner = (winners >> match) & 1;
        const unsigned total_rounds = split ? 3 : 2;
        for (unsigned round = 0; round < total_rounds; ++round) {
            if (!wait_until(replay, 1800, round_ready) ||
                fighter_id(replay.cpu, player_id) != team_character_ids[first[match]] ||
                fighter_id(replay.cpu, opponent_id) != team_character_ids[second[match]]) {
                replay.report("team-pair-stop");
                return false;
            }
            if (round == 0) {
                ++replay.matches_started;
                std::cout << "team-match index=" << match << " first=" << first[match]
                          << " second=" << second[match]
                          << " stage=" << static_cast<unsigned>(replay.cpu.work_ram[arena_id]) << '\n';
            }
            if (draw && match == 0 && round == 0 &&
                (!replay.advance(60) || !verify_draw(replay))) {
                return false;
            }
            if (!verify_independent_players(replay) || !verify_pause(replay, round % 2) ||
                !finish_round(replay, split && round == 0 ? 1 - winner : winner, natural)) {
                replay.report("team-round-stop");
                return false;
            }
        }
        std::cout << "team-match-complete index=" << match << " winner=" << winner << '\n';
    }
    if (!wait_until(replay, 1800, [](const auto &cpu) { return scene(cpu) == results_scene; }) ||
        !replay.advance(60)) {
        return false;
    }
    const unsigned second_score = std::popcount(winners);
    const unsigned first_score = team_size - second_score;
    for (unsigned index = 0; index < team_size; ++index) {
        const auto expected = (winners & (1u << index)) ? 0x0100 : 0x0001;
        if (word(replay.cpu, team_result_table + index * 2) != expected) {
            replay.report("team-score-stop");
            return false;
        }
    }
    if (word(replay.cpu, team_result_offset) != team_size * 2 ||
        word(replay.cpu, team_score) != (first_score | (second_score << 8))) {
        replay.report("team-score-stop");
        return false;
    }
    std::cout << "team-score first=" << first_score << " second=" << second_score << '\n';
    replay.report("team-results");
    SnesFrame frame;
    if (!snes_render_mode1(replay.cpu.ppu, frame) ||
        std::ranges::all_of(frame.pixels, [&frame](uint32_t pixel) {
            return pixel == frame.pixels.front();
        })) {
        return false;
    }
    if (!replay.tap_ports(first_score > second_score ? JOYPAD_START : 0,
                          second_score > first_score ? JOYPAD_START : 0, 1) ||
        !wait_until(replay, 1000, [](const auto &cpu) { return scene(cpu) == title; }) ||
        !replay.advance(180) || !replay.tap(JOYPAD_START, 35) || scene(replay.cpu) != menu) {
        return false;
    }
    return true;
}

} // namespace

int main(int argc, char **argv) {
    Team first{}, second{};
    unsigned winners = 0;
    if (argc < 5 || !parse_team(argv[2], first) || !parse_team(argv[3], second) ||
        std::ranges::any_of(first, [&](unsigned portrait) {
            return std::find(second.begin(), second.end(), portrait) != second.end();
        }) ||
        !parse_unsigned(argv[4], winners, (1u << team_size) - 1)) {
        std::cerr << "Expected a local USA ROM, two comma-separated teams of five unique portraits "
                     "(0-11, no duplicates across either team), and a five-bit match winner mask.\n";
        return 2;
    }
    bool split = false;
    bool natural = false;
    bool cancel = false;
    bool draw = false;
    for (int argument = 5; argument < argc; ++argument) {
        const std::string_view flag = argv[argument];
        if (flag == "--split") {
            split = true;
        } else if (flag == "--natural") {
            natural = true;
        } else if (flag == "--cancel") {
            cancel = true;
        } else if (flag == "--draw") {
            draw = true;
        } else {
            return 2;
        }
    }
    const auto rom = load_hard_battle_rom(argv[1]);
    if (rom.empty()) {
        std::cerr << "Unable to verify the local ROM.\n";
        return 2;
    }
    const auto storage = std::make_unique<Replay>();
    auto &replay = *storage;
    replay.character = first.front();
    const bool success = replay.boot(rom) && select_teams(replay, first, second, cancel) &&
                         verify_team_matches(replay, first, second, winners, split, natural, draw);
    replay.report(success ? "complete" : replay.result == BOOT_FRAME ? "setup-stop" : "runtime-stop");
    return success ? 0 : 1;
}
