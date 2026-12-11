#include "einstein/ai.h"
#include "einstein/evaluation.h"
#include "einstein/rules.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <stdexcept>

namespace {
using namespace einstein;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void testNormalizeWeights() {
    EvaluationWeights weights{2.0, 1.0, 1.0, -1.0, 1.6};
    require(!normalizeWeights(weights), "Valid weights should normalize");
    require(std::abs(weights.expectedProgress - 0.4) < 1e-12 &&
            std::abs(weights.threat - 0.2) < 1e-12 &&
            std::abs(weights.winInOne - 0.2) < 1e-12 &&
            std::abs(weights.material + 0.2) < 1e-12 && weights.scale == 1.6,
            "Normalization should preserve signs and scale");

    EvaluationWeights zero{0, 0, 0, 0, 1.6};
    require(normalizeWeights(zero).has_value(), "Reject all-zero weights");
    require(zero.expectedProgress == 0 && zero.threat == 0 && zero.winInOne == 0 &&
            zero.material == 0 && zero.scale == 1.6, "Failed normalization changed zero weights");

    for (double invalid : {std::numeric_limits<double>::infinity(),
                           std::numeric_limits<double>::quiet_NaN()}) {
        EvaluationWeights bad{2, 1, 1, invalid, 1.6};
        require(normalizeWeights(bad).has_value(), "Reject non-finite weights");
        require(bad.expectedProgress == 2 && bad.threat == 1 && bad.winInOne == 1 &&
                (bad.material == invalid || (std::isnan(bad.material) && std::isnan(invalid))) &&
                bad.scale == 1.6, "Failed normalization changed non-finite input");
    }
}

struct ConfigTestDirectory {
    std::filesystem::path path;
    ConfigTestDirectory() {
        const auto base = std::filesystem::temp_directory_path();
        for (unsigned i = 0; ; ++i) {
            path = base / ("einstein-ai-config-tests-" + std::to_string(i));
            if (std::filesystem::create_directory(path)) break;
        }
    }
    ~ConfigTestDirectory() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
};

void testAiConfigFiles() {
    ConfigTestDirectory temp;
    const auto path = (temp.path / "candidate.txt").string();
    AiConfig config{};
    config.weights = {0.43, 0.27, 0.31, -0.12345678901234567, 1.85};
    config.noise = 0.025;
    config.budget = {6, 12345, std::chrono::milliseconds{217}};
    for (auto strategy : {AiStrategy::RandomLegal, AiStrategy::Greedy,
                          AiStrategy::Expectiminimax, AiStrategy::IterativeExpectiminimax}) {
        config.strategy = strategy;
        require(!saveAiConfig(path, config), "Saving a valid AI config failed");
        const auto loaded = loadAiConfig(path);
        const auto* result = std::get_if<AiConfig>(&loaded);
        require(result && result->strategy == strategy, "Strategy did not round-trip");
        const auto& w = result->weights;
        require(w.expectedProgress == config.weights.expectedProgress &&
                w.threat == config.weights.threat && w.winInOne == config.weights.winInOne &&
                w.material == config.weights.material && w.scale == config.weights.scale &&
                result->noise == config.noise, "AI config lost precision or changed weights");
        require(result->budget.maxDepth == config.budget.maxDepth &&
                result->budget.maxNodes == config.budget.maxNodes &&
                result->budget.timeLimit == config.budget.timeLimit, "Search budget did not round-trip");
    }

    const auto readSavedText = [&]() {
        std::ifstream in(path, std::ios::binary);
        require(in.is_open(), "Expected saved config to exist");
        return std::string(std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{});
    };
    const std::string validText = readSavedText();
    const auto checkRejectedSave = [&](const AiConfig& bad) {
        require(saveAiConfig(path, bad).has_value(), "Invalid config was saved");
        require(readSavedText() == validText, "Rejected save changed the file");
    };
    auto bad = config;
    bad.noise = -0.1;
    checkRejectedSave(bad);
    for (double badScale : {0.0, -1.6, std::numeric_limits<double>::infinity()}) {
        bad = config;
        bad.weights.scale = badScale;
        checkRejectedSave(bad);
    }
    bad = config;
    bad.budget.timeLimit = std::chrono::milliseconds{-1};
    checkRejectedSave(bad);
    require(saveAiConfig(temp.path.string(), config).has_value(), "Saving to a directory should fail");

    const auto writeTextAndLoad = [&](const std::string& text) {
        std::ofstream out(path);
        out << text;
        out.close();
        require(static_cast<bool>(out), "Could not write test config fixture");
        return loadAiConfig(path);
    };

    const auto replaceLineAndReject = [&](const std::string& prefix,
                                          const std::string& replacement,
                                          const std::string& expectedToken) {
        const auto start = validText.find(prefix);
        require(start != std::string::npos, "Missing expected key in saved config");
        const auto end = validText.find('\n', start);
        require(end != std::string::npos, "Expected newline-terminated key line");
        auto text = validText;
        text.replace(start, end - start + 1, replacement);
        const auto result = writeTextAndLoad("# fixture\n\n" + text);
        const auto* error = std::get_if<std::string>(&result);
        require(error && error->find(expectedToken) != std::string::npos,
                "Malformed config error did not identify the bad field");
        if (!replacement.empty()) {
            auto line = 3 + std::count(validText.begin(), validText.begin() + start, '\n');
            if (replacement.find('\n') != replacement.size() - 1) ++line; // duplicate key
            require(error->find(path + ":" + std::to_string(line) + ":") == 0,
                    "Malformed config error did not identify the source line");
        }
    };

    replaceLineAndReject("max_nodes=", "", "max_nodes");
    replaceLineAndReject("max_nodes=", "max_nodes=1\nmax_nodes=2\n", "max_nodes");
    replaceLineAndReject("max_nodes=", "max_nodes=-1\n", "max_nodes");
    replaceLineAndReject("max_nodes=", "max_nodes=2oops\n", "max_nodes");
    replaceLineAndReject("rule_version=", "rule_version=course_v2\n", "rule_version");
    replaceLineAndReject("feature_version=", "feature_version=1\n", "feature_version");
    replaceLineAndReject("strategy=", "strategy=Minimax\n", "strategy");
    for (const char* badScaleLine : {"scale=0.0\n", "scale=-1.6\n", "scale=inf\n"}) {
        replaceLineAndReject("scale=", badScaleLine, "scale");
    }
    {
        const auto result = writeTextAndLoad(validText + "turn=0.0\n");
        const auto* error = std::get_if<std::string>(&result);
        require(error && error->find("unknown key") != std::string::npos,
                "Config loader should reject unknown keys");
    }

    // Comments, blank lines, and surrounding whitespace must load without altering values.
    {
        auto formatted = std::string("# comment line\n\n  ") + validText;
        const auto pos = formatted.find("strategy=");
        formatted.replace(pos, std::string("strategy=").size(), "  strategy = ");
        const auto loaded = writeTextAndLoad(formatted);
        const auto* ok = std::get_if<AiConfig>(&loaded);
        require(ok && ok->strategy == config.strategy &&
                ok->weights.scale == config.weights.scale &&
                ok->budget.timeLimit == config.budget.timeLimit,
                "Loader should ignore comments/blank lines and trim whitespace");
    }

    // Verify the repository default config file itself loads with the documented v2 baseline.
    {
        auto defaultPath = std::filesystem::path(__FILE__).parent_path().parent_path() / "configs" / "ai_default.txt";
        if (!std::filesystem::exists(defaultPath)) {
            defaultPath = std::filesystem::path("configs") / "ai_default.txt";
        }
        const auto loaded = loadAiConfig(defaultPath.string());
        const auto* ok = std::get_if<AiConfig>(&loaded);
        require(ok && ok->strategy == AiStrategy::Expectiminimax &&
                ok->weights.expectedProgress == 0.45 &&
                ok->weights.threat == 0.25 &&
                ok->weights.winInOne == 0.30 &&
                ok->weights.material == 0.00 &&
                ok->weights.scale == 1.60 &&
                ok->noise == 0.00 &&
                ok->budget.maxDepth == 8 &&
                ok->budget.maxNodes == 0 &&
                ok->budget.timeLimit == std::chrono::milliseconds{300},
                "Repository configs/ai_default.txt failed to match expected v2 baseline");
    }
}

void testBotzoneAiConfig() {
    const auto config = makeBotzoneAiConfig();
    require(config.strategy == AiStrategy::IterativeExpectiminimax,
            "Botzone should use iterative Hard search");
    require(config.budget.maxDepth == 10 && config.budget.maxNodes == 0 &&
            config.budget.timeLimit == std::chrono::milliseconds{600},
            "Expected depth 10, unlimited nodes and a 600 ms Botzone search budget");
}

void testAiLayoutSelection() {
    for (Difficulty level : {Difficulty::Easy, Difficulty::Normal}) {
        std::mt19937 engine(42), reference(42);
        for (int i = 0; i < 8; ++i) {
            require(chooseAiLayout(level, engine) == sampleLayout(reference),
                    "Easy and Normal should follow the seeded layout shuffle sequence");
        }
    }

    std::mt19937 engine(17);
    const Layout layout = chooseAiLayout(Difficulty::Hard, engine);
    require(layout == orderedLayout, "Hard should use the current ordered opening template");
    require(initializeBoard(layout, layout).has_value(), "Hard template must be legal for both colors");
}

void testEvaluation() {
    GameState game;
    game.board[3][3] = Piece{Color::Red, 3};
    game.board[0][0] = Piece{Color::Red, 6};
    game.board[4][4] = Piece{Color::Blue, 1};
    game.board[3][4] = Piece{Color::Blue, 2};
    const double redScore = std::tanh(1.60 * (0.45 * 0.5 + 0.25 * 0.46875 + 0.30 * 5.0 / 6.0));
    for (Color side : {Color::Red, Color::Blue}) {
        const double sign = side == Color::Red ? 1.0 : -1.0;
        const auto f = extractFeatures(game, side);
        require(std::abs(f.expectedProgress - sign * 0.5) < 1e-9, "Weighted progress");
        require(std::abs(f.threat - sign * 0.46875) < 1e-9, "Leading piece threat");
        require(std::abs(f.winInOne - sign * 5.0 / 6.0) < 1e-9, "Five winning dice faces");
        require(f.material == 0.0, "Equal piece counts");
        require(std::abs(evaluate(game, side, {}) - sign * redScore) < 1e-9, "Easy score and perspective");
    }
    game.board[3][4].reset();
    require(std::abs(extractFeatures(game, Color::Red).material - 1.0 / 6.0) < 1e-9, "One extra piece");
    game.board[3][3].reset();
    game.board[4][4] = Piece{Color::Red, 3};
    game.phase = Phase::Finished;
    game.winner = Color::Red;
    require(evaluate(game, Color::Red, {}) == 1.0 && evaluate(game, Color::Blue, {}) == -1.0,
            "Terminal score must take priority");
}

GameState twoPieceGame(Color side, Position from, Position enemy) {
    GameState game;
    game.turn = side;
    game.phase = Phase::NeedMove;
    game.dice = 2;
    game.board[from.y][from.x] = Piece{side, 2};
    game.board[enemy.y][enemy.x] = Piece{side == Color::Red ? Color::Blue : Color::Red, 4};
    return game;
}

void testEasyChoices() {
    const auto easy = makeAiConfig(Difficulty::Easy);
    require(easy.strategy == AiStrategy::Greedy, "Easy should use Greedy");
    struct Case { Color side; Position from; Position enemy; Position expected; const char* reason; };
    const Case cases[] = {
        {Color::Red,  {1, 1}, {4, 4}, {2, 2}, "Red should maximize red progress"},
        {Color::Blue, {3, 3}, {0, 0}, {2, 2}, "Blue should maximize blue progress"},
        {Color::Red,  {3, 3}, {0, 3}, {4, 4}, "Red should take the goal"},
        {Color::Blue, {1, 1}, {4, 1}, {0, 0}, "Blue should take the goal"},
        {Color::Red,  {1, 1}, {2, 1}, {2, 1}, "Capture the last enemy away from the goal"},
        {Color::Red,  {4, 1}, {0, 3}, {4, 2}, "Only legal edge move"},
    };
    std::mt19937 engine(17);
    for (const auto& c : cases) {
        const GameState game = twoPieceGame(c.side, c.from, c.enemy);
        for (int i = 0; i < 16; ++i) {
            const auto m = chooseMove(game, easy, engine);
            require(m && m->from.x == c.from.x && m->from.y == c.from.y &&
                    m->to.x == c.expected.x && m->to.y == c.expected.y, c.reason);
        }
    }
    GameState inactive = twoPieceGame(Color::Red, {1, 1}, {4, 4});
    inactive.phase = Phase::NeedRoll;
    inactive.dice.reset();
    require(!chooseMove(inactive, easy, engine), "No move before a roll");
    inactive = twoPieceGame(Color::Red, {4, 4}, {0, 3});
    inactive.phase = Phase::Finished;
    inactive.winner = Color::Red;
    inactive.dice.reset();
    require(!chooseMove(inactive, easy, engine), "No move after a win");
}

void testGreedyTies() {
    const auto game = twoPieceGame(Color::Red, {1, 1}, {4, 4});
    auto config = makeAiConfig(Difficulty::Easy);
    std::mt19937 engine(42);
    // No captures here. With scale 1.6 the diagonal leads by about 0.4 times the progress weight.
    for (double progressWeight : {0.0, 1e-6, 1e-5}) {
        config.weights = {progressWeight, 0.0, 0.0, 1.0 - progressWeight, 1.60};
        bool right = false, down = false, diagonal = false;
        for (int i = 0; i < 64; ++i) {
            const auto move = chooseMove(game, config, engine);
            require(move && !validateMove(game, *move), "Tiebreak returned an illegal move");
            if (move->to.x == 1) down = true;
            else if (move->to.y == 1) right = true;
            else diagonal = true;
        }
        const bool tied = progressWeight <= 1e-6;
        require(diagonal && right == tied && down == tied, "Only moves within tolerance should share the tie");
    }
}

void testRandomLegalRouting() {
    const auto game = twoPieceGame(Color::Red, {1, 1}, {4, 4});
    AiConfig baseline;
    baseline.strategy = AiStrategy::RandomLegal;
    std::mt19937 viaConfig(42), direct(42);
    for (int i = 0; i < 16; ++i) {
        const auto picked = chooseMove(game, baseline, viaConfig);
        const auto expected = chooseRandomLegalMove(game, direct);
        require(picked && expected && picked->to.x == expected->to.x && picked->to.y == expected->to.y,
                "RandomLegal routing should preserve the baseline");
    }
}

void testNormalLookahead() {
    auto normal = makeAiConfig(Difficulty::Normal);
    require(normal.strategy == AiStrategy::Expectiminimax && normal.noise == 0.0,
            "Normal should default to two-ply search without noise");
    auto easy = makeAiConfig(Difficulty::Easy);
    easy.weights = normal.weights = {1.0, 0.0, 0.0, 0.0, 1.60};
    const auto game = twoPieceGame(Color::Red, {1, 1}, {3, 3});
    std::mt19937 engine(17);
    const auto greedy = chooseMove(game, easy, engine);
    require(greedy && greedy->to.x == 2 && greedy->to.y == 2, "Easy should advance diagonally");
    bool sawRight = false, sawDown = false;
    for (int i = 0; i < 64; ++i) {
        const auto move = chooseMove(game, normal, engine);
        require(move && !validateMove(game, *move), "Normal must return a legal move");
        require(move->to.x != 2 || move->to.y != 2, "Normal should avoid losing its last piece");
        sawRight |= move->to.x == 2;
        sawDown |= move->to.y == 2;
    }
    require(sawRight && sawDown, "Both equally safe moves should be eligible");

    normal.noise = 0.08;
    const auto nearGoal = twoPieceGame(Color::Blue, {1, 1}, {4, 1});
    const auto win = chooseMove(nearGoal, normal, engine);
    require(win && win->to.x == 0 && win->to.y == 0, "Normal should take an immediate win with noise enabled");
    normal.noise = 0.25;
    for (int i = 0; i < 64; ++i) {
        const auto move = chooseMove(game, normal, engine);
        require(move && (move->to.x != 2 || move->to.y != 2),
                "Noise must not cause Normal to pick a guaranteed forced-loss blunder");
    }
    const auto finished = std::get<AppliedMove>(applyMove(nearGoal, *win)).next;
    require(!chooseMove(finished, normal, engine), "Normal must stop after a win");
    auto beforeRoll = game;
    beforeRoll.phase = Phase::NeedRoll;
    beforeRoll.dice.reset();
    require(!chooseMove(beforeRoll, normal, engine), "Normal must wait for the actual root roll");
}

double sixFaceReference(const GameState& game, const Move& move, const EvaluationWeights& weights) {
    auto child = std::get<AppliedMove>(applyMove(game, move)).next;
    if (child.winner) return evaluate(child, game.turn, weights);

    child.phase = Phase::NeedMove;
    double sum = 0.0;
    for (int face = 1; face <= 6; ++face) {
        child.dice = face;
        const auto replies = generateLegalMoves(child);
        require(!replies.empty(), "Reference fixture must allow a reply on every face");
        double lowest = std::numeric_limits<double>::infinity();
        for (const auto& reply : replies) {
            const auto leaf = std::get<AppliedMove>(applyMove(child, reply)).next;
            lowest = std::min(lowest, evaluate(leaf, game.turn, weights));
        }
        sum += lowest;
    }
    return sum / 6.0;
}

void testNormalDiceWeights() {
    const auto normal = makeAiConfig(Difficulty::Normal);
    for (Color side : {Color::Red, Color::Blue}) {
        // Opponent owns 1 and 5. Face groups have sizes 1, 3, 2.
        // Equal group weighting favors the diagonal. Equal face weighting favors the horizontal move.
        const bool red = side == Color::Red;
        const Color enemy = red ? Color::Blue : Color::Red;
        const Position from = red ? Position{0, 0} : Position{4, 4};
        const Position one = red ? Position{2, 0} : Position{2, 4};
        const Position five = red ? Position{1, 2} : Position{3, 2};
        auto game = twoPieceGame(side, from, one);
        game.board[one.y][one.x] = Piece{enemy, 1};
        game.board[five.y][five.x] = Piece{enemy, 5};

        std::mt19937 engine(17);
        const auto initialEngine = engine;
        const auto picked = chooseMove(game, normal, engine);
        require(picked && !validateMove(game, *picked), "Normal must choose a legal weighted reply");
        require(picked->to.y == from.y, "Normal should prefer the horizontal root move for either side");
        const double pickedScore = sixFaceReference(game, *picked, normal.weights);
        for (const auto& other : generateLegalMoves(game)) {
            if (other.to.y == from.y) continue;
            require(pickedScore > sixFaceReference(game, other, normal.weights) + 1e-6,
                    "Grouped search must agree with the unique best move under six distinct faces");
        }
        require(engine == initialEngine, "A unique best move without noise needs no random draws");
    }
}
void testHardDepthAndFallback() {
    auto hard = makeAiConfig(Difficulty::Hard);
    require(hard.strategy == AiStrategy::IterativeExpectiminimax, "Hard must use iterative search");
    hard.budget.timeLimit = std::chrono::milliseconds{0};
    std::mt19937 engine(17);

    for (Color side : {Color::Red, Color::Blue}) {
        const bool red = side == Color::Red;
        const Color enemy = red ? Color::Blue : Color::Red;
        const Position from = red ? Position{1, 1} : Position{3, 3};
        const Position one = red ? Position{3, 0} : Position{1, 4};
        const Position five = red ? Position{2, 1} : Position{2, 3};
        auto game = twoPieceGame(side, from, one);
        game.board[one.y][one.x] = Piece{enemy, 1};
        game.board[five.y][five.x] = Piece{enemy, 5};

        // Exhaustive six-face enumeration gives unique optima at depths 1, 2, 3:
        // diagonal, horizontal capture of piece 5, diagonal again.
        const Position diagonal{2, 2};
        const Position expected[] = {diagonal, five, diagonal};
        std::size_t twoLayerNodes = 0;
        hard.budget.maxNodes = 0;
        for (int depth = 1; depth <= 3; ++depth) {
            hard.budget.maxDepth = depth;
            const auto result = searchHardMove(game, hard, engine);
            require(result.completedDepth == depth && !result.budgetExhausted,
                    "Hard should complete the requested depth");
            const auto target = expected[depth - 1];
            require(result.move && !validateMove(game, *result.move) &&
                    result.move->to.x == target.x && result.move->to.y == target.y,
                    "Hard should choose the exhaustive optimum for this depth and color");
            if (depth == 2) twoLayerNodes = result.nodes;
        }

        // Interrupt the second layer just before completion, after its best move was explored.
        hard.budget.maxNodes = twoLayerNodes - 1;
        const auto interrupted = searchHardMove(game, hard, engine);
        require(interrupted.budgetExhausted && interrupted.nodes == hard.budget.maxNodes &&
                interrupted.completedDepth == 1 && interrupted.move &&
                interrupted.move->to.x == diagonal.x && interrupted.move->to.y == diagonal.y,
                "An incomplete second layer must preserve the first layer's best move");
        const auto routed = chooseMove(game, hard, engine);
        require(routed && routed->to.x == diagonal.x && routed->to.y == diagonal.y,
                "The public Hard entry must honor the node budget");

        hard.budget.maxNodes = 1;
        const auto fallback = searchHardMove(game, hard, engine);
        require(fallback.budgetExhausted && fallback.nodes == 1 && fallback.completedDepth == 0 &&
                fallback.move && !validateMove(game, *fallback.move),
                "Hard needs a legal fallback before any layer completes");
    }

    const auto winning = twoPieceGame(Color::Red, {3, 3}, {0, 3});
    const auto win = chooseMove(winning, hard, engine);
    require(win && win->to.x == 4 && win->to.y == 4, "A tight budget must allow an immediate win");
    const auto finished = std::get<AppliedMove>(applyMove(winning, *win)).next;
    require(!chooseMove(finished, hard, engine), "Hard must stop after a win");
    require(!chooseMove(GameState{}, hard, engine), "Hard must wait for the root roll");
}
}  // namespace

int main() {
    using namespace einstein;
    try {
        testNormalizeWeights();
        testAiConfigFiles();
        testBotzoneAiConfig();
        testAiLayoutSelection();
        testEvaluation();
        testEasyChoices();
        testGreedyTies();
        testRandomLegalRouting();
        testNormalLookahead();
        testNormalDiceWeights();
        testHardDepthAndFallback();
    } catch (const std::runtime_error& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    std::mt19937 engine(42);
    GameState game;
    game.board = *initializeBoard(orderedLayout, orderedLayout);
    if (chooseRandomLegalMove(game, engine)) return 1;
    game.phase = Phase::NeedMove;
    game.dice = 2;
    bool sawHorizontal = false;
    bool sawOther = false;
    for (int i = 0; i < 128; ++i) {
        const auto choice = chooseRandomLegalMove(game, engine);
        if (!choice || validateMove(game, *choice)) {
            std::cerr << "RandomLegal must return a legal move for the existing roll\n";
            return 1;
        }
        if (choice->from.y == choice->to.y) sawHorizontal = true;
        else sawOther = true;
    }
    if (!sawHorizontal || !sawOther) return 1;
    if (chooseRandomMove({}, engine) ||
        distanceToGoal({1, 3}, Color::Red) != 3 ||
        distanceToGoal({0, 2}, Color::Blue) != 2) {
        return 1;
    }
    const auto move = chooseRandomMove({Move{{1, 1}, {2, 1}}}, engine);
    return move && move->from.x == 1 && move->from.y == 1 &&
           move->to.x == 2 && move->to.y == 1 ? 0 : 1;
}
