#include "einstein/ai.h"
#include "einstein/evaluation.h"
#include "einstein/rules.h"

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace einstein;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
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

void testGreedyTiesAndRouting() {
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
    for (Difficulty level : {Difficulty::Normal, Difficulty::Hard}) {
        const auto fallback = makeAiConfig(level);
        require(fallback.strategy == AiStrategy::RandomLegal, "Pending search difficulty should use RandomLegal");
        std::mt19937 viaConfig(42), direct(42);
        for (int i = 0; i < 16; ++i) {
            const auto picked = chooseMove(game, fallback, viaConfig);
            const auto expected = chooseRandomLegalMove(game, direct);
            require(picked && expected && picked->to.x == expected->to.x && picked->to.y == expected->to.y,
                    "RandomLegal routing should preserve the baseline");
        }
    }
}
}  // namespace

int main() {
    using namespace einstein;
    try {
        testEvaluation();
        testEasyChoices();
        testGreedyTiesAndRouting();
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
