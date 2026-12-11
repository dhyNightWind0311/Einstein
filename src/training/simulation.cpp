#include "einstein/simulation.h"
#include "einstein/rules.h"

#include <random>
#include <charconv>
#include <chrono>
#include <fstream>
#include <optional>
#include <sstream>
#include <system_error>
#include <unordered_set>
#include <utility>

#include <algorithm>
#include <cmath>
#include <numeric>


namespace einstein {

namespace {

std::optional<std::uint32_t> parseScenarioSeed(const std::string& text) {
    std::uint32_t value{};
    const char* first = text.data();
    const char* last = first + text.size();
    const auto [end, error] = std::from_chars(first, last, value, 10);
    if (error != std::errc{} || end != last) {
        return std::nullopt;
    }
    return value;
}

SideStats summarizeSide(const std::vector<PairReport>& pairs, Color firstColor) {
    SideStats stats;
    std::vector<double> times;
    double depthSum = 0;

    auto collect = [&](const GameReport& game, Color color) {
        for (const auto& s : game.decisions) {
            if (s.mover != color) continue;
            times.push_back(s.elapsedMs);
            if (!s.completedDepth.has_value()) continue;

            const int depth = *s.completedDepth;
            ++stats.hardDecisions;
            depthSum += depth;
            if (!stats.minDepth || depth < *stats.minDepth) {
                stats.minDepth = depth;
            }
            stats.totalNodes += s.nodes;
            if (s.budgetExhausted) ++stats.exhaustedCount;
        }
    };

    const Color secondColor = (firstColor == Color::Red ? Color::Blue : Color::Red);
    for (const auto& pair : pairs) {
        collect(pair.candidateAsRed, firstColor);
        collect(pair.candidateAsBlue, secondColor);
    }

    stats.decisions = times.size();
    if (stats.hardDecisions > 0) {
        stats.meanDepth = depthSum / stats.hardDecisions;
    }
    if (times.empty()) return stats;

    std::sort(times.begin(), times.end());
    const auto percentile = [&](double p) {
        const auto rank = static_cast<std::size_t>(std::ceil(p * times.size()));
        return times[rank - 1];
    };
    stats.meanMs = std::accumulate(times.begin(), times.end(), 0.0) / times.size();
    stats.p50Ms = percentile(0.50);
    stats.p95Ms = percentile(0.95);
    stats.p99Ms = percentile(0.99);
    stats.maxMs = times.back();
    return stats;
}

}  // namespace


Scenario makeScenario(const std::string& id, 
                      std::uint32_t layoutSeed, 
                      std::uint32_t diceSeed, 
                      std::uint32_t strategySeed) {
    Scenario scenario{};
    scenario.id = id;
    scenario.strategySeed = strategySeed;

    std::mt19937 layoutEngine(layoutSeed);
    scenario.redLayout = sampleLayout(layoutEngine);
    scenario.blueLayout = sampleLayout(layoutEngine);

    std::mt19937 diceEngine(diceSeed);
    std::uniform_int_distribution<int> dice(1, 6);
    for (int& roll : scenario.diceRolls) {
        roll = dice(diceEngine);
    }
    return scenario;
}

ScenarioListResult loadScenarioFile(const std::string& path) {
    std::ifstream input(path);
    if (!input.is_open()) {
        return path + ": cannot open scenario file";
    }

    std::vector<Scenario> scenarios;
    std::unordered_set<std::string> seenIds;
    std::string line;
    std::size_t lineNumber = 0;
    while (std::getline(input, line)) {
        ++lineNumber;
        std::istringstream row(line);
        std::string layoutText;
        if (!(row >> layoutText)) continue;
        if (layoutText.front() == '#') continue;

        const std::string location = path + ":" + std::to_string(lineNumber);
        std::string diceText;
        std::string strategyText;
        if (!(row >> diceText >> strategyText)) {
            return location + ": expected layout_seed dice_seed strategy_seed";
        }
        std::string extra;
        if (row >> extra) {
            return location + ": unexpected fourth field '" + extra + "'";
        }
        const auto layoutSeed = parseScenarioSeed(layoutText);
        if (!layoutSeed) {
            return location + ": invalid layout_seed '" + layoutText + "'";
        }
        const auto diceSeed = parseScenarioSeed(diceText);
        if (!diceSeed) {
            return location + ": invalid dice_seed '" + diceText + "'";
        }
        const auto strategySeed = parseScenarioSeed(strategyText);
        if (!strategySeed) {
            return location + ": invalid strategy_seed '" + strategyText + "'";
        }
        const std::string id =
            std::to_string(*layoutSeed) + "-" +
            std::to_string(*diceSeed) + "-" +
            std::to_string(*strategySeed);

        if (!seenIds.insert(id).second) {
            return location + ": duplicate scenario '" + id + "'";
        }
        scenarios.push_back(makeScenario(id, *layoutSeed, *diceSeed, *strategySeed));
    }
    if (input.bad()) {
        return path + ": error while reading scenario file";
    }
    if (scenarios.empty()) {
        return path + ": scenario file contains no scenarios";
    }
    return scenarios;
}

GameReportResult playGame(const Scenario& scenario, const AiConfig& redConfig, const AiConfig& blueConfig) {
    const auto board = initializeBoard(scenario.redLayout, scenario.blueLayout);
    if (!board) {
        return scenario.id + ": invalid starting layout";
    }
    GameState game{};
    game.board = *board;
    std::mt19937 strategyEngine(scenario.strategySeed);
    std::vector<DecisionSample> decisions;

    for (std::size_t ply = 0; ply < scenario.diceRolls.size(); ++ply) {
        const int roll = scenario.diceRolls[ply];
        const Color mover = game.turn;
        const auto turnError = [&](const std::string& reason) {
            return scenario.id + ": ply " + std::to_string(ply + 1) + " (" +
                   std::string(colorName(mover)) + ", dice " + std::to_string(roll) + "): " + reason;
        };
        if (roll < 1 || roll > 6) return turnError("expected dice from 1 to 6");
        game.dice = roll;
        game.phase = Phase::NeedMove;

        const AiConfig& config = mover == Color::Red ? redConfig : blueConfig;
        DecisionSample sample{mover, 0.0, std::nullopt};
        std::optional<Move> move;
        const auto start = std::chrono::steady_clock::now();
        if (config.strategy == AiStrategy::IterativeExpectiminimax) {
            const auto search = searchHardMove(game, config, strategyEngine);
            move = search.move;
            sample.completedDepth = search.completedDepth;
            sample.nodes = search.nodes;
            sample.budgetExhausted = search.budgetExhausted;
        } else {
            move = chooseMove(game, config, strategyEngine);
        }
        sample.elapsedMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start).count();

        if (!move) return turnError("AI returned no move");
        const auto result = applyMove(game, *move);
        if (const auto* error = std::get_if<std::string>(&result)) return turnError(*error);

        decisions.push_back(sample);
        game = std::get<AppliedMove>(result).next;
        if (game.winner) return GameReport{*game.winner, std::move(decisions)};
    }
    return scenario.id + ": dice sequence exhausted before game finished";
}

MatchReportResult runPairedMatches(const std::vector<Scenario>& scenarios,
                                   const AiConfig& candidate,
                                   const AiConfig& opponent,
                                   std::size_t gameCount) {
    if (gameCount == 0 || gameCount % 2 != 0) {
        return std::string{"gameCount must be a positive even number"};
    }
    const std::size_t pairCount = gameCount / 2;
    if (pairCount > scenarios.size()) {
        return std::string{"not enough scenarios for requested gameCount"};
    }
    MatchReport report;
    report.pairs.reserve(pairCount);

    std::size_t redWins = 0;
    std::size_t blueWins = 0;
    std::size_t totalPlies = 0;

    for (std::size_t i = 0; i < pairCount; ++i) {
        const auto& scenario = scenarios[i];
        auto first = playGame(scenario, candidate, opponent);
        if (const auto* error = std::get_if<std::string>(&first)) {
            return "candidate as Red: " + *error;
        }
        auto second = playGame(scenario, opponent, candidate);
        if (const auto* error = std::get_if<std::string>(&second)) {
            return "candidate as Blue: " + *error;
        }

        auto& redGame = std::get<GameReport>(first);
        auto& blueGame = std::get<GameReport>(second);
        const int wonRed = (redGame.winner == Color::Red);
        const int wonBlue = (blueGame.winner == Color::Blue);
        const double score = (wonRed + wonBlue) / 2.0;

        redWins += wonRed;
        blueWins += wonBlue;
        totalPlies += redGame.decisions.size() + blueGame.decisions.size();
        report.pairs.push_back({scenario.id, std::move(redGame), std::move(blueGame), score});
    }

    const double n = static_cast<double>(pairCount);
    report.winRateAsRed = redWins / n;
    report.winRateAsBlue = blueWins / n;
    report.winRate = (redWins + blueWins) / (2.0 * n);
    report.meanPlies = static_cast<double>(totalPlies) / gameCount;

    if (pairCount > 1) {
        double sumSquared = 0;
        for (const auto& pair : report.pairs) {
            const double diff = pair.score - report.winRate;
            sumSquared += diff * diff;
        }
        const double se = std::sqrt(sumSquared / (n * (n - 1.0)));
        report.standardError = se;
        report.ciLow = report.winRate - 1.96 * se;
        report.ciHigh = report.winRate + 1.96 * se;
    }

    report.candidateStats = summarizeSide(report.pairs, Color::Red);
    report.opponentStats = summarizeSide(report.pairs, Color::Blue);
    return report;
}

}  // namespace einstein
