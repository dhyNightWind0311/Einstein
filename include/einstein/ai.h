#pragma once

#include "einstein/types.h"
#include "einstein/evaluation.h"

#include <random>
#include <vector>
#include <chrono>
#include <cstddef>
#include <string>
#include <variant>
#include <optional>


namespace einstein {

std::optional<Move> chooseRandomMove(const std::vector<Move>& legalMoves, std::mt19937& engine);
std::optional<Move> chooseRandomLegalMove(const GameState& game, std::mt19937& engine);

enum class AiStrategy { 
    RandomLegal, 
    Greedy, 
    Expectiminimax,
    IterativeExpectiminimax
};

struct SearchBudget {
    int maxDepth = 8;
    std::size_t maxNodes = 0;
    std::chrono::milliseconds timeLimit{300};
};

struct AiConfig {
    AiStrategy strategy = AiStrategy::RandomLegal;
    EvaluationWeights weights{};
    double noise = 0.0;
    SearchBudget budget{};
};

using AiConfigResult = std::variant<AiConfig, std::string>;

AiConfigResult loadAiConfig(const std::string& path);
std::optional<std::string> saveAiConfig(const std::string& path, const AiConfig& config);
std::optional<std::string> normalizeWeights(EvaluationWeights& weights);

struct HardSearchResult {
    std::optional<Move> move;
    int completedDepth = 0;
    std::size_t nodes = 0;
    bool budgetExhausted = false;
};

AiConfig makeAiConfig(Difficulty difficulty);

AiConfig makeBotzoneAiConfig();
Layout chooseAiLayout(Difficulty difficulty, std::mt19937& engine);

std::optional<Move> chooseGreedyMove(const GameState& game,
                                     const EvaluationWeights& weights,
                                     std::mt19937& engine);
std::optional<Move> chooseNormalMove(const GameState& game, const AiConfig& config, std::mt19937& engine);

HardSearchResult searchHardMove(const GameState& game, const AiConfig& config, std::mt19937& engine);

std::optional<Move> chooseMove(const GameState& game, const AiConfig& config, std::mt19937& engine);

}  // namespace einstein
