#include "training_cli.h"

#include <iostream>
#include <string_view>
#include <unordered_set>

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        std::cout << "Usage: einstein_tune --initial CONFIG --opponent CONFIG "
                     "--train-suite SCENARIOS --validation-suite SCENARIOS "
                     "--train-games N --val-games N --output CONFIG\n"
                     "Evaluate the initial baseline on both suites and save its parameters. "
                     "Game counts are totals, two per scenario.\n";
        return 0;
    }
    try {
        using namespace einstein;
        using namespace einstein::training_cli;

        const auto args = parseOptions(argc, argv, {
            "--initial", "--opponent", "--train-suite", "--validation-suite",
            "--train-games", "--val-games", "--output"
        });
        const auto trainGames = parseGameCount(args.at("--train-games"));
        const auto valGames = parseGameCount(args.at("--val-games"));
        const auto initial = valueOrThrow(loadAiConfig(args.at("--initial")));
        const auto opponent = valueOrThrow(loadAiConfig(args.at("--opponent")));
        const auto train = valueOrThrow(loadScenarioFile(args.at("--train-suite")));
        const auto validation = valueOrThrow(loadScenarioFile(args.at("--validation-suite")));

        std::unordered_set<std::string> trainIds;
        for (const auto& scenario : train) trainIds.insert(scenario.id);
        for (const auto& scenario : validation) {
            if (trainIds.count(scenario.id)) {
                throw std::runtime_error("Scenario appears in both train and validation: " + scenario.id);
            }
        }

        const auto trainReport = valueOrThrow(runPairedMatches(train, initial, opponent, trainGames));
        const auto valReport = valueOrThrow(runPairedMatches(validation, initial, opponent, valGames));
        const auto& outputPath = args.at("--output");
        prepareOutput(outputPath);
        if (auto error = saveAiConfig(outputPath, initial)) {
            throw std::runtime_error(*error);
        }
        printSummary("train", trainReport);
        printSummary("validation", valReport);
        std::cout << "Saved initial baseline to " << outputPath << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
