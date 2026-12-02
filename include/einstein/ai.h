#pragma once

#include "einstein/types.h"
#include "einstein/evaluation.h"

#include <random>
#include <vector>


namespace einstein {

std::optional<Move> chooseRandomMove(const std::vector<Move>& legalMoves, std::mt19937& engine);
std::optional<Move> chooseRandomLegalMove(const GameState& game, std::mt19937& engine);

enum class AiStrategy { RandomLegal, Greedy };

struct AiConfig {
    AiStrategy strategy = AiStrategy::RandomLegal;
    EvaluationWeights weights{};
};

AiConfig makeAiConfig(Difficulty difficulty);
std::optional<Move> chooseGreedyMove(const GameState& game,
                                     const EvaluationWeights& weights,
                                     std::mt19937& engine);

std::optional<Move> chooseMove(const GameState& game, const AiConfig& config, std::mt19937& engine);

}  // namespace einstein
