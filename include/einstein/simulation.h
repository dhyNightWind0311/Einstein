#pragma once

#include "einstein/types.h"
#include "einstein/rules.h"
#include "einstein/ai.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include <variant>
#include <cstddef>
#include <optional>


namespace einstein {

struct Scenario {
    std::string id;
    Layout redLayout, blueLayout;
    std::array<int, 100> diceRolls;
    std::uint32_t strategySeed;
};

Scenario makeScenario(const std::string& id, 
                      std::uint32_t layoutSeed, 
                      std::uint32_t diceSeed,
                      std::uint32_t strategySeed);

using ScenarioListResult = std::variant<std::vector<Scenario>, std::string>;
ScenarioListResult loadScenarioFile(const std::string& path);

struct DecisionSample {
    Color mover;
    double elapsedMs;
    std::optional<int> completedDepth;
    std::size_t nodes = 0;
    bool budgetExhausted = false;
};

struct GameReport {
    Color winner;
    std::vector<DecisionSample> decisions;
};

using GameReportResult = std::variant<GameReport, std::string>;
GameReportResult playGame(const Scenario& scenario, const AiConfig& redConfig, const AiConfig& blueConfig);

struct PairReport {
    std::string scenarioId;
    GameReport candidateAsRed, candidateAsBlue;
    double score;
};

struct SideStats {
    std::size_t decisions = 0;
    double meanMs = 0, p50Ms = 0, p95Ms = 0, p99Ms = 0, maxMs = 0;
    std::size_t hardDecisions = 0;
    std::size_t totalNodes = 0;
    std::size_t exhaustedCount = 0;
    std::optional<double> meanDepth;
    std::optional<int> minDepth;
};

struct MatchReport {
    std::vector<PairReport> pairs;
    double winRate = 0;
    std::optional<double> standardError, ciLow, ciHigh;
    double winRateAsRed = 0, winRateAsBlue = 0;
    double meanPlies = 0;
    SideStats candidateStats, opponentStats;
};

using MatchReportResult = std::variant<MatchReport, std::string>;

MatchReportResult runPairedMatches(const std::vector<Scenario>& scenarios,
                                   const AiConfig& candidate,
                                   const AiConfig& opponent,
                                   std::size_t gameCount);

}  // namespace einstein
