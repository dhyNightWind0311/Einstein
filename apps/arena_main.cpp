#include "training_cli.h"

#include <iostream>
#include <string_view>
#include <fstream>

namespace {

void writeArenaCsv(const std::filesystem::path& path,
                   const einstein::MatchReport& report) {
    using namespace einstein;

    training_cli::prepareOutput(path);
    std::ofstream out(path);
    if (!out) {
        throw std::runtime_error("Cannot open CSV: " + path.string());
    }
    out << "scenario_id,candidate_color,winner,plies,candidate_win,pair_score\n";

    for (const auto& pair : report.pairs) {
        const auto writeGame = [&](Color candidateColor, const GameReport& game) {
            out << pair.scenarioId << ','
                << colorName(candidateColor) << ','
                << colorName(game.winner) << ','
                << game.decisions.size() << ','
                << (game.winner == candidateColor ? 1 : 0) << ','
                << pair.score << '\n';
        };
        writeGame(Color::Red, pair.candidateAsRed);
        writeGame(Color::Blue, pair.candidateAsBlue);
    }

    out.close();
    if (!out) {
        throw std::runtime_error("Failed to finish writing CSV: " + path.string());
    }
}

}  // namespace


int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        std::cout << "Usage: einstein_arena --candidate CONFIG --opponent CONFIG "
                     "--suite SCENARIOS --games N --output CSV\n"
                     "N is the total number of games, two per scenario.\n";
        return 0;
    }
    try {
        using namespace einstein;
        using namespace einstein::training_cli;

        const auto args = parseOptions(argc, argv, {
            "--candidate", "--opponent", "--suite", "--games", "--output"
        });
        const auto games = parseGameCount(args.at("--games"));
        const auto candidate = valueOrThrow(loadAiConfig(args.at("--candidate")));
        const auto opponent = valueOrThrow(loadAiConfig(args.at("--opponent")));
        const auto scenarios = valueOrThrow(loadScenarioFile(args.at("--suite")));

        const auto report = valueOrThrow(runPairedMatches(scenarios, candidate, opponent, games));
        writeArenaCsv(args.at("--output"), report);
        printSummary("arena", report);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
