#include "einstein/ai.h"
#include "einstein/rules.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <iomanip>

#include <charconv>
#include <fstream>
#include <locale>
#include <map>
#include <sstream>
#include <string_view>
#include <system_error>
#include <iterator>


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

std::string trimConfigText(const std::string& text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

std::optional<double> parseFiniteDouble(const std::string& text) {
    std::istringstream input(text);
    input.imbue(std::locale::classic());
    double value = 0.0;
    if (!(input >> value)) {
        return std::nullopt;
    }
    if (input.peek() != std::char_traits<char>::eof()) {
        return std::nullopt;
    }
    if (!std::isfinite(value)) {
        return std::nullopt;
    }
    return value;
}

template <typename Int>
std::optional<Int> parseNonnegativeInteger(const std::string& text) {
    if (text.empty() || text.front() == '-') {
        return std::nullopt;
    }

    Int value{};
    const char* first = text.data();
    const char* last = first + text.size();
    const auto [end, error] = std::from_chars(first, last, value);

    if (error != std::errc{} || end != last) {
        return std::nullopt;
    }
    return value;
}

std::string_view configStrategyName(AiStrategy strategy) {
    switch (strategy) {
        case AiStrategy::RandomLegal:
            return "RandomLegal";
        case AiStrategy::Greedy:
            return "Greedy";
        case AiStrategy::Expectiminimax:
            return "Expectiminimax";
        case AiStrategy::IterativeExpectiminimax:
            return "IterativeExpectiminimax";
    }
    return {};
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

AiConfigResult loadAiConfig(const std::string& path) {
    std::ifstream input(path);
    if (!input.is_open()) {
        return path + ": cannot open AI config";
    }

    const std::string_view requiredKeys[] = {
        "rule_version", "feature_version", "strategy",
        "expected_progress", "threat", "win_in_one", "material",
        "scale", "noise", "max_depth", "max_nodes", "time_limit_ms"
    };
    struct ConfigField {
        std::string value;
        std::size_t line;
    };
    std::map<std::string, ConfigField> fields;
    std::string line;
    std::size_t lineNumber = 0;

    while (std::getline(input, line)) {
        ++lineNumber;
        line = trimConfigText(line);
        if (line.empty() || line.front() == '#') {
            continue;
        }

        const std::string location = path + ":" + std::to_string(lineNumber);
        const auto equal = line.find('=');
        if (equal == std::string::npos) {
            return location + ": expected key=value";
        }

        const std::string key = trimConfigText(line.substr(0, equal));
        const std::string value = trimConfigText(line.substr(equal + 1));
        if (key.empty() || value.empty()) {
            return location + ": key and value must both be present";
        }

        const auto found = std::find(std::begin(requiredKeys),
                                    std::end(requiredKeys), key);
        if (found == std::end(requiredKeys)) {
            return location + ": unknown key '" + key + "'";
        }
        if (!fields.emplace(key, ConfigField{value, lineNumber}).second) {
            return location + ": duplicate key '" + key + "'";
        }
    }
    if (input.bad()) {
        return path + ": error while reading AI config";
    }
    for (const auto key : requiredKeys) {
        const std::string name(key);
        if (fields.find(name) == fields.end()) {
            return path + ": missing key '" + name + "'";
        }
    }
    const auto locationOf = [&](const char* key) {
        return path + ":" + std::to_string(fields.at(key).line);
    };
    if (fields.at("rule_version").value != "course_v1") {
        return locationOf("rule_version") + ": rule_version must be course_v1";
    }
    if (fields.at("feature_version").value != "2") {
        return locationOf("feature_version") + ": feature_version must be 2";
    }

    AiConfig config{};
    const std::string& strategy = fields.at("strategy").value;
    if (strategy == "RandomLegal") {
        config.strategy = AiStrategy::RandomLegal;
    } else if (strategy == "Greedy") {
        config.strategy = AiStrategy::Greedy;
    } else if (strategy == "Expectiminimax") {
        config.strategy = AiStrategy::Expectiminimax;
    } else if (strategy == "IterativeExpectiminimax") {
        config.strategy = AiStrategy::IterativeExpectiminimax;
    } else {
        return locationOf("strategy") + ": unknown strategy '" + strategy + "'";
    }

    struct DoubleField {
        const char* key;
        double* destination;
    };

    const DoubleField doubleFields[] = {
        {"expected_progress", &config.weights.expectedProgress},
        {"threat",            &config.weights.threat},
        {"win_in_one",        &config.weights.winInOne},
        {"material",          &config.weights.material},
        {"scale",             &config.weights.scale},
        {"noise",             &config.noise}
    };

    for (const auto& field : doubleFields) {
        const auto value = parseFiniteDouble(fields.at(field.key).value);
        if (!value) {
            return locationOf(field.key) + ": '" + field.key + "' must be a finite number";
        }
        *field.destination = *value;
    }
    if (config.weights.scale <= 0.0) {
        return locationOf("scale") + ": scale must be positive";
    }
    if (config.noise < 0.0) {
        return locationOf("noise") + ": noise must be nonnegative";
    }

    const auto depth = parseNonnegativeInteger<int>(fields.at("max_depth").value);
    if (!depth) {
        return locationOf("max_depth") + ": max_depth must be a nonnegative integer in range";
    }

    const auto nodes = parseNonnegativeInteger<std::size_t>(fields.at("max_nodes").value);
    if (!nodes) {
        return locationOf("max_nodes") + ": max_nodes must be a nonnegative integer in range";
    }

    using Milliseconds = std::chrono::milliseconds;
    const auto timeMs = parseNonnegativeInteger<Milliseconds::rep>(fields.at("time_limit_ms").value);
    if (!timeMs) {
        return locationOf("time_limit_ms") + ": time_limit_ms must be a nonnegative integer in range";
    }

    config.budget.maxDepth = *depth;
    config.budget.maxNodes = *nodes;
    config.budget.timeLimit = Milliseconds{*timeMs};
    return config;
}

std::optional<std::string> normalizeWeights(EvaluationWeights& weights) {
    const double sum =
        std::abs(weights.expectedProgress) +
        std::abs(weights.threat) +
        std::abs(weights.winInOne) +
        std::abs(weights.material);

    if (!std::isfinite(sum)) {
        return std::string{"Cannot normalize weights: non-finite absolute sum"};
    }
    if (sum == 0.0) {
        return std::string{"Cannot normalize weights: all four weights are zero"};
    }

    weights.expectedProgress /= sum;
    weights.threat /= sum;
    weights.winInOne /= sum;
    weights.material /= sum;
    return std::nullopt;
}

std::optional<std::string> saveAiConfig(const std::string& path, const AiConfig& config) {
    const std::string_view strategy = configStrategyName(config.strategy);
    if (strategy.empty()) {
        return path + ": unknown AI strategy";
    }
    const EvaluationWeights& weights = config.weights;
    if (!std::isfinite(weights.expectedProgress) ||
        !std::isfinite(weights.threat) ||
        !std::isfinite(weights.winInOne) ||
        !std::isfinite(weights.material) ||
        !std::isfinite(weights.scale)) {
        return path + ": weights and scale must be finite";
    }
    if (weights.scale <= 0.0) {
        return path + ": scale must be positive";
    }
    if (!std::isfinite(config.noise) || config.noise < 0.0) {
        return path + ": noise must be finite and nonnegative";
    }
    if (config.budget.maxDepth < 0) {
        return path + ": max_depth must be nonnegative";
    }
    if (config.budget.timeLimit.count() < 0) {
        return path + ": time_limit_ms must be nonnegative";
    }

    std::ofstream output(path);
    if (!output.is_open()) {
        return path + ": cannot open AI config for writing";
    }
    output.imbue(std::locale::classic());
    output << std::setprecision(std::numeric_limits<double>::max_digits10);
    output << "rule_version=course_v1\n"
           << "feature_version=2\n"
           << "strategy="          << strategy                        << '\n'
           << "expected_progress=" << weights.expectedProgress        << '\n'
           << "threat="            << weights.threat                  << '\n'
           << "win_in_one="        << weights.winInOne                << '\n'
           << "material="          << weights.material                << '\n'
           << "scale="             << weights.scale                   << '\n'
           << "noise="             << config.noise                    << '\n'
           << "max_depth="         << config.budget.maxDepth          << '\n'
           << "max_nodes="         << config.budget.maxNodes          << '\n'
           << "time_limit_ms="     << config.budget.timeLimit.count() << '\n';
    output.close();
    if (!output) {
        return path + ": failed to write complete AI config";
    }
    return std::nullopt;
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
    config.weights = EvaluationWeights{0.45, 0.25, 0.30, 0.00, 1.60};
    config.noise = 0.0;
    config.budget.maxDepth = 10;
    config.budget.maxNodes = 0;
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
