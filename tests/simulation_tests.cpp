#include "einstein/simulation.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <unordered_set>

namespace {
using namespace einstein;

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

bool near(double first, double second) {
    return std::abs(first - second) < 1e-10;
}

void testScenarioStreams() {
    const auto base = makeScenario("base", 1, 2, 3);
    const auto layout = makeScenario("layout", 4, 2, 3);
    const auto dice = makeScenario("dice", 1, 5, 3);
    const auto strategy = makeScenario("strategy", 1, 2, 6);
    require(layout.diceRolls == base.diceRolls && layout.strategySeed == base.strategySeed,
            "Layout seed changed other streams");
    require(dice.redLayout == base.redLayout && dice.blueLayout == base.blueLayout &&
            dice.strategySeed == base.strategySeed, "Dice seed changed other streams");
    require(strategy.redLayout == base.redLayout && strategy.blueLayout == base.blueLayout &&
            strategy.diceRolls == base.diceRolls && strategy.strategySeed == 6,
            "Strategy seed should only affect decisions");
}

void testScenarioFiles(const std::filesystem::path& directory) {
    struct Split { const char* file; std::size_t count; };
    std::unordered_set<std::string> ids;
    for (const auto split : {Split{"train.txt", 300}, Split{"validation.txt", 500},
                             Split{"test.txt", 1000}}) {
        const auto result = loadScenarioFile((directory / split.file).string());
        if (const auto* error = std::get_if<std::string>(&result)) throw std::runtime_error(*error);
        const auto& scenarios = std::get<std::vector<Scenario>>(result);
        require(scenarios.size() == split.count, "Unexpected repository scenario count");
        for (const auto& scenario : scenarios) {
            require(ids.insert(scenario.id).second, "Repository suites share a scenario ID");
        }
    }
}

void testScenarioParser() {
    std::filesystem::path dir;
    for (unsigned i = 0; ; ++i) {
        dir = std::filesystem::temp_directory_path() / ("einstein-scenario-tests-" + std::to_string(i));
        if (std::filesystem::create_directory(dir)) break;
    }
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::error_code ignored; std::filesystem::remove_all(path, ignored); }
    } cleanup{dir};
    const auto path = (dir / "scenarios.txt").string();
    const auto load = [&](const std::string& rows) {
        std::ofstream out(path);
        out << "# layout dice strategy\n\n" << rows;
        out.close();
        require(static_cast<bool>(out), "Could not write scenario fixture");
        return loadScenarioFile(path);
    };
    const auto scenarios = std::get<std::vector<Scenario>>(load("9 8 7\n000 1 4294967295\n"));
    require(scenarios.size() == 2 && scenarios[0].id == "9-8-7" &&
            scenarios[1].id == "0-1-4294967295", "Scenario order or numeric ID changed");
    for (const char* row : {"1 2", "1 2 3 4", "-1 2 3", "1 2x 3", "1 2 4294967296", "01 2 3"}) {
        const auto result = load(std::string{"1 2 3\n"} + row);
        const auto* error = std::get_if<std::string>(&result);
        require(error && error->find(path + ":4:") == 0, "Expected a scenario error on the fourth line");
    }
    require(std::holds_alternative<std::string>(load("")), "Empty suite should be rejected");
}

void testSelfPlayAndLimits() {
    const AiConfig random{};
    std::vector<Scenario> scenarios{makeScenario("first", 1, 2, 3), makeScenario("second", 4, 5, 6)};
    for (std::size_t count : {0, 3, 6}) {
        require(std::holds_alternative<std::string>(runPairedMatches(scenarios, random, random, count)),
                "Expected invalid game count to fail");
    }
    for (std::size_t count : {2, 4}) {
        auto report = std::get<MatchReport>(runPairedMatches(scenarios, random, random, count));
        require(report.pairs.size() == count / 2 && report.winRate == 0.5, "Invalid self-play score");
        for (std::size_t i = 0; i < report.pairs.size(); ++i) {
            const auto& pair = report.pairs[i];
            require(pair.scenarioId == scenarios[i].id && pair.score == 0.5 &&
                    pair.candidateAsRed.winner == pair.candidateAsBlue.winner,
                    "Identical seeded self-play should split each pair");
        }
        if (count == 2) {
            require(!report.standardError && !report.ciLow && !report.ciHigh, "Single-pair CI is undefined");
        } else {
            require(report.standardError == 0.0 && report.ciLow == 0.5 && report.ciHigh == 0.5,
                    "Constant pair scores should have zero standard error");
        }
    }
    scenarios[1].diceRolls[0] = 7;
    const auto failed = runPairedMatches(scenarios, random, random, 4);
    const auto* error = std::get_if<std::string>(&failed);
    require(error && error->find("candidate as Red") != error->npos &&
            error->find("second") != error->npos && error->find("dice 7") != error->npos,
            "A bad scenario must abort the batch with context");
}

void testRoleStatistics() {
    AiConfig hard = makeAiConfig(Difficulty::Hard);
    hard.budget.maxNodes = 1;
    hard.budget.timeLimit = std::chrono::milliseconds{0};
    std::vector<Scenario> scenarios;
    for (unsigned i = 0; i < 24; ++i) {
        scenarios.push_back(makeScenario(std::to_string(i), 3*i, 3*i+1, 3*i+2));
    }
    const auto report = std::get<MatchReport>(runPairedMatches(scenarios, hard, AiConfig{}, 48));
    std::vector<double> hardTimes, randomTimes;
    std::vector<int> depths;
    std::size_t nodes = 0, exhausted = 0, redWins = 0, blueWins = 0;
    double scoreSquares = 0;
    for (const auto& pair : report.pairs) {
        const int red = pair.candidateAsRed.winner == Color::Red;
        const int blue = pair.candidateAsBlue.winner == Color::Blue;
        const double score = (red + blue) / 2.0;
        require(pair.score == score, "Wrong candidate score after color swap");
        redWins += red;
        blueWins += blue;
        scoreSquares += score * score;
        for (const auto* game : {&pair.candidateAsRed, &pair.candidateAsBlue}) {
            require(game->decisions.size() <= 69, "Game exceeded the legal ply bound");
            for (const auto& step : game->decisions) {
                const bool candidateMoved = (game == &pair.candidateAsRed) == (step.mover == Color::Red);
                require(candidateMoved == step.completedDepth.has_value(), "Hard samples attributed to wrong side");
                (candidateMoved ? hardTimes : randomTimes).push_back(step.elapsedMs);
                if (candidateMoved) {
                    depths.push_back(*step.completedDepth);
                    nodes += step.nodes;
                    exhausted += step.budgetExhausted;
                }
            }
        }
    }
    const double n = scenarios.size();
    const double rate = (redWins + blueWins) / (2*n);
    const double se = std::sqrt((scoreSquares / n - rate * rate) / (n - 1));
    require(se > 0 && near(report.winRate, rate) && near(report.winRateAsRed, redWins/n) &&
            near(report.winRateAsBlue, blueWins/n), "Expected variable scores and correct color win rates");
    require(report.standardError && near(*report.standardError, se) && report.ciLow && report.ciHigh &&
            near(*report.ciLow, rate - 1.96*se) && near(*report.ciHigh, rate + 1.96*se),
            "CI must use paired scenarios as samples");
    require(near(report.meanPlies, (hardTimes.size() + randomTimes.size()) / (2*n)), "Incorrect mean plies");
    const auto checkTimes = [](std::vector<double>& times, const SideStats& stats) {
        require(!times.empty() && stats.decisions == times.size(), "Missing decision samples");
        std::sort(times.begin(), times.end());
        const auto size = times.size();
        require(near(stats.meanMs, std::accumulate(times.begin(), times.end(), 0.0) / size) &&
                stats.p50Ms == times[(50*size-1)/100] && stats.p95Ms == times[(95*size-1)/100] &&
                stats.p99Ms == times[(99*size-1)/100] && stats.maxMs == times.back(), "Incorrect latency summary");
    };
    checkTimes(hardTimes, report.candidateStats);
    checkTimes(randomTimes, report.opponentStats);
    const auto& h = report.candidateStats;
    require(h.hardDecisions == depths.size() && h.totalNodes == nodes && exhausted > 0 &&
            h.exhaustedCount == exhausted && h.minDepth == *std::min_element(depths.begin(), depths.end()) &&
            h.meanDepth && near(*h.meanDepth, std::accumulate(depths.begin(), depths.end(), 0.0) / depths.size()),
            "Incorrect Hard search summary");
    const auto& r = report.opponentStats;
    require(!r.hardDecisions && !r.totalNodes && !r.exhaustedCount && !r.minDepth && !r.meanDepth,
            "RandomLegal should have no Hard statistics");
}
}  // namespace

int main(int argc, char** argv) {
    try {
        require(argc == 2, "Expected path to repository experiment suites");
        testScenarioStreams();
        testScenarioFiles(argv[1]);
        testScenarioParser();
        testSelfPlayAndLimits();
        testRoleStatistics();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
