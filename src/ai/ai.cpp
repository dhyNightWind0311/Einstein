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


namespace {

struct DiceGroup {
    std::vector<int> candidates;
    int representative;
    int count;
};

std::vector<DiceGroup> groupEquivalentDice(const GameState& game) {
    std::vector<DiceGroup> groups;

    for (int face : {1, 2, 3, 4, 5, 6}) {
        const auto candidates = getSelectablePieces(game.board, game.turn, face);
        const auto found = std::find_if(groups.begin(), groups.end(), [&](const DiceGroup& group) {
            return group.candidates == candidates;
        });
        if (found == groups.end()) {
            groups.push_back({candidates, face, 1});
        } else {
            found->count++;
        }
    }
    return groups;
}

double scoreAfterRootMove(const GameState& afterRoot, Color rootColor, const EvaluationWeights& weights) {
    if (afterRoot.winner) {
        return evaluate(afterRoot, rootColor, weights);
    }
    double total = 0.0;
    for (const DiceGroup& group : groupEquivalentDice(afterRoot)) {
        GameState replyState = afterRoot;
        replyState.dice = group.representative;
        replyState.phase = Phase::NeedMove;
        double worstForRoot = std::numeric_limits<double>::infinity();

        for (const Move& reply : generateLegalMoves(replyState)) {
            const auto result = applyMove(replyState, reply);
            const auto& leaf = std::get<AppliedMove>(result).next;
            const double value = evaluate(leaf, rootColor, weights);
            worstForRoot = std::min(worstForRoot, value);
        }
        total += group.count * worstForRoot;
    }
    return total / 6.0;
}

using SearchClock = std::chrono::steady_clock;

struct SearchContext {
    const SearchBudget& budget;
    std::optional<SearchClock::time_point> deadline;
    std::size_t nodes = 0;
    bool exhausted = false;
};

struct Candidate {
    Move move;
    GameState child;
    double score;
};

bool budgetExhausted(SearchContext& ctx) {
    if (ctx.deadline && SearchClock::now() >= *ctx.deadline) {
        ctx.exhausted = true;
    }
    return ctx.exhausted;
}

bool enterNode(SearchContext& ctx) {
    if (budgetExhausted(ctx)) return false;
    if (ctx.budget.maxNodes > 0 && ctx.nodes >= ctx.budget.maxNodes) {
        ctx.exhausted = true;
        return false;
    }
    ++ctx.nodes;
    return true;
}

std::optional<double> searchValue(const GameState& game, 
                                  int remainingMoves, 
                                  Color rootColor, 
                                  const EvaluationWeights& weights,
                                  SearchContext& ctx) {
    if (!enterNode(ctx)) return std::nullopt;
    if (game.winner || remainingMoves == 0) {
        return evaluate(game, rootColor, weights);
    }
    if (game.phase == Phase::NeedRoll) {
        double total = 0.0;
        for (const auto& group : groupEquivalentDice(game)) {
            GameState rolled = game;
            rolled.phase = Phase::NeedMove;
            rolled.dice = group.representative;
            const auto value = searchValue(rolled, remainingMoves, rootColor, weights, ctx);

            if (!value) return std::nullopt;
            total += group.count * (*value);
        }
        return total / 6.0;
    }
    // game.phase == Phase::NeedMove
    const bool maximizing = (game.turn == rootColor);
    double best = maximizing
        ? -std::numeric_limits<double>::infinity()
        :  std::numeric_limits<double>::infinity();

    for (const Move& move : generateLegalMoves(game)) {
        const auto result = applyMove(game, move);
        const auto& child = std::get<AppliedMove>(result).next;
        const auto value = searchValue(child, remainingMoves - 1, rootColor, weights, ctx);

        if (!value) return std::nullopt;
        best = maximizing ? std::max(best, *value) : std::min(best, *value);
    }
    return best;
}

} // namespace


std::optional<Move> chooseNormalMove(const GameState& game, const AiConfig& config, std::mt19937& engine) {
    const auto legal = generateLegalMoves(game);
    if (legal.empty()) return std::nullopt;
    if (legal.size() == 1) return legal.front();

    const Color rootColor = game.turn;
    std::vector<std::pair<Move, double>> scored;
    double bestScore = -std::numeric_limits<double>::infinity();

    for (const Move& move : legal) {
        const auto result = applyMove(game, move);
        const auto& child = std::get<AppliedMove>(result).next;
        if (child.winner == rootColor) {
            return move;
        }
        double score = scoreAfterRootMove(child, rootColor, config.weights);
        if (config.noise > 0.0 && score > -0.99) {
            std::uniform_real_distribution<double> noise(-config.noise, config.noise);
            score = std::clamp(score + noise(engine), -0.985, 0.985);
        }
        scored.emplace_back(move, score);
        bestScore = std::max(bestScore, score);
    }

    const double tieTolerance = 1e-6;
    std::vector<Move> bestMoves;
    for (const auto& [move, score] : scored) {
        if (std::abs(score - bestScore) < tieTolerance) {
            bestMoves.push_back(move);
        }
    }

    if (bestMoves.size() == 1) return bestMoves.front();
    return chooseRandomMove(bestMoves, engine);
}

HardSearchResult searchHardMove(const GameState& game, const AiConfig& config, std::mt19937& engine) {
    const auto start = SearchClock::now();
    SearchContext ctx{config.budget, std::nullopt};
    if (config.budget.timeLimit.count() > 0) {
        ctx.deadline = start + config.budget.timeLimit;
    }

    HardSearchResult answer{};
    const auto legal = generateLegalMoves(game);
    if (legal.empty()) return answer;

    answer.move = legal.front();
    if (legal.size() == 1) return answer;

    std::vector<Candidate> candidates;
    candidates.reserve(legal.size());
    const Color rootColor = game.turn;

    for (const Move& move : legal) {
        const auto result = applyMove(game, move);
        const auto& child = std::get<AppliedMove>(result).next;
        if (child.winner == rootColor) {
            answer.move = move;
            return answer;
        }
        candidates.push_back({move, child, 0.0});
    }

    constexpr double tieTolerance = 1e-6;
    std::vector<Move> bestMoves;
    bestMoves.reserve(candidates.size());

    for (int depth = 1; depth <= config.budget.maxDepth; ++depth) {
        if (budgetExhausted(ctx)) break;
        double bestScore = -std::numeric_limits<double>::infinity();

        for (Candidate& candidate : candidates) {
            const auto score = searchValue(candidate.child, depth - 1, rootColor, config.weights, ctx);
            if (!score) break;
            candidate.score = *score;
            bestScore = std::max(bestScore, *score);
        }
        if (budgetExhausted(ctx)) break;

        bestMoves.clear();
        for (const Candidate& candidate : candidates) {
            if (std::abs(candidate.score - bestScore) < tieTolerance) {
                bestMoves.push_back(candidate.move);
            }
        }
        if (bestMoves.size() == 1) {
            answer.move = bestMoves.front();
        } else {
            answer.move = chooseRandomMove(bestMoves, engine);
        }
        answer.completedDepth = depth;
    }
    
    answer.nodes = ctx.nodes;
    answer.budgetExhausted = ctx.exhausted;
    return answer;
}

AiConfig makeAiConfig(Difficulty difficulty) {
    AiConfig config;
    switch (difficulty) {
        case Difficulty::Easy:
            config.strategy = AiStrategy::Greedy;
            break;
        case Difficulty::Normal:
            config.strategy = AiStrategy::Expectiminimax;
            break;
        case Difficulty::Hard:
            config.strategy = AiStrategy::IterativeExpectiminimax;
            break;
    }
    return config;
}

AiConfig makeBotzoneAiConfig() {
    AiConfig config = makeAiConfig(Difficulty::Hard);
    config.budget.maxDepth = 10;
    config.budget.maxNodes = 0;
    // Botzone enforces 1s/256MB per normal run (2s only on the first turn, which is layout here),
    // so cap search at 600ms to leave safety margin for startup, JSON I/O, and jitter.
    config.budget.timeLimit = std::chrono::milliseconds{600};
    return config;
}

Layout chooseAiLayout(Difficulty difficulty, std::mt19937& engine) {
    if (difficulty == Difficulty::Hard) {
        constexpr Layout initialHardLayout{1, 2, 3, 4, 5, 6};
        return initialHardLayout;
    }
    return sampleLayout(engine);
}

std::optional<Move> chooseMove(const GameState& game, const AiConfig& config, std::mt19937& engine) {
    switch (config.strategy) {
        case AiStrategy::RandomLegal:
            return chooseRandomLegalMove(game, engine);
        case AiStrategy::Greedy:
            return chooseGreedyMove(game, config.weights, engine);
        case AiStrategy::Expectiminimax:
            return chooseNormalMove(game, config, engine);
        case AiStrategy::IterativeExpectiminimax:
            return searchHardMove(game, config, engine).move;
    }
    return std::nullopt;
}


}  // namespace einstein
