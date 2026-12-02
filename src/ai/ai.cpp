#include "einstein/ai.h"
#include "einstein/rules.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>


namespace einstein {

std::optional<Move> chooseRandomMove(const std::vector<Move>& legalMoves, std::mt19937& engine) {
    if (legalMoves.empty()) {
        return std::nullopt;
    }
    std::uniform_int_distribution<std::size_t> index(0, legalMoves.size() - 1);
    return legalMoves[index(engine)];
}

std::optional<Move> chooseRandomLegalMove(const GameState& game, std::mt19937& engine) {
    const auto legalMoves = generateLegalMoves(game);
    return chooseRandomMove(legalMoves, engine);
}

std::optional<Move> chooseGreedyMove(const GameState& game,
                                     const EvaluationWeights& weights,
                                     std::mt19937& engine) {
    const auto legal = generateLegalMoves(game);
    if (legal.empty()) return std::nullopt;
    if (legal.size() == 1) return legal.front();

    constexpr double tieTolerance = 1e-6;
    const Color perspective = game.turn;
    double bestScore = -std::numeric_limits<double>::infinity();
    std::vector<std::pair<Move, double>> scored;

    for (const Move& move : legal) {
        const auto result = applyMove(game, move);
        const auto& child = std::get<AppliedMove>(result).next;
        const double score = evaluate(child, perspective, weights);
        scored.emplace_back(move, score);
        bestScore = std::max(bestScore, score);
    }

    std::vector<Move> bestMoves;
    for (const auto& [move, score] : scored) {
        if (std::abs(score - bestScore) < tieTolerance) {
            bestMoves.push_back(move);
        }
    }

    if (bestMoves.size() == 1) return bestMoves.front();
    return chooseRandomMove(bestMoves, engine);
}

AiConfig makeAiConfig(Difficulty difficulty) {
    AiConfig config;
    if (difficulty == Difficulty::Easy) {
        config.strategy = AiStrategy::Greedy;
    }
    return config;
}

std::optional<Move> chooseMove(const GameState& game, const AiConfig& config, std::mt19937& engine) {
    switch (config.strategy) {
        case AiStrategy::RandomLegal:
            return chooseRandomLegalMove(game, engine);
        case AiStrategy::Greedy:
            return chooseGreedyMove(game, config.weights, engine);
    }
    return std::nullopt;
}


}  // namespace einstein
