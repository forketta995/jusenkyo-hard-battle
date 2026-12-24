#include "hard_battle_local_match.h"
#include "hard_battle_rom.h"

#include <memory>
#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <string_view>

namespace {

using namespace hard_battle_local_match;

bool verify_match(Replay &replay, unsigned winner, bool natural, bool split) {
    const unsigned rounds = split ? 3 : 2;
    for (unsigned round = 0; round < rounds; ++round) {
        const unsigned round_winner = split && round == 0 ? 1 - winner : winner;
        if (!wait_until(replay, 1200, round_ready) || !verify_independent_players(replay) ||
            !verify_pause(replay, round % 2) ||
            !finish_round(replay, round_winner, natural)) {
            return false;
        }
    }
    return wait_until(replay, 1200, [](const auto &cpu) { return scene(cpu) == select_scene; }) &&
           replay.advance(35);
}

bool parse_portrait(std::string_view text, unsigned &portrait) {
    const auto result = std::from_chars(text.data(), text.data() + text.size(), portrait);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size() &&
           portrait < std::size(character_ids);
}

} // namespace

int main(int argc, char **argv) {
    const auto storage = std::make_unique<Replay>();
    auto &replay = *storage;
    unsigned second = 0;
    if (argc < 4 || !parse_portrait(argv[2], replay.character) || !parse_portrait(argv[3], second)) {
        std::cerr << "Expected a local USA ROM path, two portrait indices, optional winner (0 or 1), "
                     "--natural, --split, --rematch and --arena CURSOR.\n";
        return 2;
    }
    unsigned winner = 0;
    if (argc >= 5 && (!parse_portrait(argv[4], winner) || winner > 1)) {
        return 2;
    }
    bool natural = false;
    bool split = false;
    bool rematch = false;
    unsigned arena = arenas[(replay.character * 10 + second + winner) % std::size(arenas)];
    for (int argument = 5; argument < argc; ++argument) {
        const std::string_view flag = argv[argument];
        if (flag == "--natural") {
            natural = true;
        } else if (flag == "--split") {
            split = true;
        } else if (flag == "--rematch") {
            rematch = true;
        } else if (flag == "--arena" && ++argument < argc) {
            const std::string_view cursor = argv[argument];
            const auto result = std::from_chars(cursor.data(), cursor.data() + cursor.size(), arena);
            if (result.ec != std::errc{} || result.ptr != cursor.data() + cursor.size() ||
                std::find(std::begin(arenas), std::end(arenas), arena) == std::end(arenas)) {
                return 2;
            }
        } else {
            return 2;
        }
    }
    const auto rom = load_hard_battle_rom(argv[1]);
    if (rom.empty()) {
        std::cerr << "Unable to verify the local ROM.\n";
        return 2;
    }
    bool success = replay.boot(rom) && enter_versus(replay) && select_fighters(replay, second, arena);
    if (success) {
        replay.report("match");
        ++replay.matches_started;
        success = verify_match(replay, winner, natural, split);
    }
    if (success && rematch) {
        replay.character = (replay.character + 1) % std::size(character_ids);
        second = (second + 1) % std::size(character_ids);
        success = select_fighters(replay, second, arena == 1 ? 2 : 1) &&
                  verify_independent_players(replay);
        if (success) {
            ++replay.matches_started;
            replay.report("rematch");
        }
    }
    replay.report(success ? "complete" : replay.result == BOOT_FRAME ? "setup-stop" : "runtime-stop");
    return success ? 0 : 1;
}
