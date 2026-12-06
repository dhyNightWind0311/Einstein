#include "einstein/rules.h"

#include <algorithm>
#include <iostream>
#include <random>
#include <vector>

namespace {
bool testLegalMoves() {
    using namespace einstein;
    const auto sameMove = [](const Move& a, const Move& b) {
        return a.from.x == b.from.x && a.from.y == b.from.y && a.to.x == b.to.x && a.to.y == b.to.y;
    };
    for (Color side : {Color::Red, Color::Blue}) {
        GameState game;
        game.turn = side;
        const auto pos = [side](int x, int y) -> Position {
            return side == Color::Red ? Position{x, y} : Position{4 - x, 4 - y};
        };
        const auto place = [&](Position square, Piece piece) { game.board[square.y][square.x] = piece; };
        const Position edge = pos(4, 1);
        const Position center = pos(2, 2);
        place(edge, {side, 3});
        place(center, {side, 6});
        place(pos(3, 2), {side, 1}); // Friendly capture remains legal.
        place(pos(3, 3), {side == Color::Red ? Color::Blue : Color::Red, 2});
        const std::vector<Move> expected{{edge, pos(4, 2)}, {center, pos(3, 2)},
                                         {center, pos(2, 3)}, {center, pos(3, 3)}};
        game.dice = 4;
        if (!generateLegalMoves(game).empty()) return false;
        game.phase = Phase::NeedMove;
        const auto moves = generateLegalMoves(game);
        if (!std::is_permutation(moves.begin(), moves.end(), expected.begin(), expected.end(), sameMove)) return false;
        game.dice = 3;
        const auto exact = generateLegalMoves(game);
        if (exact.size() != 1 || !sameMove(exact.front(), expected.front())) return false;
        game.phase = Phase::Finished;
        if (!generateLegalMoves(game).empty()) return false;
    }
    return true;
}
}

int main() {
    using namespace einstein;
    if (!testLegalMoves()) {
        std::cerr << "Unexpected legal moves for an edge piece or a fallback candidate\n";
        return 1;
    }
    std::mt19937 layoutEngine(42);
    std::mt19937 replayEngine(42);
    bool sawShuffledLayout = false;
    for (int i = 0; i < 128; ++i) {
        const Layout layout = sampleLayout(layoutEngine);
        if (!std::is_permutation(layout.begin(), layout.end(), orderedLayout.begin()) ||
            layout != sampleLayout(replayEngine)) {
            std::cerr << "Expected a reproducible permutation of 1 through 6\n";
            return 1;
        }
        if (layout != orderedLayout) sawShuffledLayout = true;
    }
    if (!sawShuffledLayout) {
        std::cerr << "All 128 layouts were ordered\n";
        return 1;
    }

    const auto board = initializeBoard(orderedLayout, Layout{6, 5, 4, 3, 2, 1});
    if (!board || initializeBoard(orderedLayout, Layout{1, 1, 3, 4, 5, 6})) {
        return 1;
    }
    constexpr int expected[5][5] = {
        {1, 2, 3, 0, 0}, {4, 5, 0, 0, 0}, {6, 0, 0, 0, -1},
        {0, 0, 0, -2, -3}, {0, 0, -4, -5, -6}
    };
    for (int y = 0; y < boardSize; ++y) {
        for (int x = 0; x < boardSize; ++x) {
            const auto& cell = (*board)[y][x];
            int value = cell ? cell->number : 0;
            if (cell && cell->color == Color::Blue) {
                value = -value;
            }
            if (value != expected[y][x]) {
                return 1;
            }
        }
    }

    Board position{};
    position[0][0] = Piece{Color::Red, 1};
    position[0][1] = Piece{Color::Red, 3};
    position[0][2] = Piece{Color::Red, 6};
    position[4][4] = Piece{Color::Blue, 4};

    struct SelectionCase {
        Color color;
        int dice;
        std::vector<int> expected;
    };
    const SelectionCase cases[] = {
        {Color::Red, 4, {3, 6}},
        {Color::Red, 2, {1, 3}},
        {Color::Red, 3, {3}},
        {Color::Blue, 4, {4}},
        {Color::Blue, 1, {4}},
        {Color::Blue, 6, {4}},
        {Color::Red, 0, {}},
        {Color::Red, 7, {}}
    };
    for (const auto& test : cases) {
        if (getSelectablePieces(position, test.color, test.dice) != test.expected) {
            std::cerr << "Unexpected candidates for "
                      << colorName(test.color)
                      << " with dice " << test.dice << '\n';
            return 1;
        }
    }
    position[4][4].reset();
    if (!getSelectablePieces(position, Color::Blue, 4).empty()) {
        std::cerr << "A side with no pieces should have no candidates\n";
        return 1;
    }

    const auto checkLegalMovesMatchValidate = [](const GameState& state) {
        const auto generated = generateLegalMoves(state);
        std::vector<Move> validated;
        for (int fy = 0; fy < boardSize; ++fy) {
            for (int fx = 0; fx < boardSize; ++fx) {
                for (int ty = 0; ty < boardSize; ++ty) {
                    for (int tx = 0; tx < boardSize; ++tx) {
                        const Move candidate{{fx, fy}, {tx, ty}};
                        if (!validateMove(state, candidate)) {
                            validated.push_back(candidate);
                        }
                    }
                }
            }
        }
        if (generated.size() != validated.size()) return false;
        for (const Move& move : generated) {
            const auto match = [&](const Move& other) {
                return other.from.x == move.from.x && other.from.y == move.from.y &&
                       other.to.x == move.to.x && other.to.y == move.to.y;
            };
            if (std::count_if(generated.begin(), generated.end(), match) != 1 ||
                std::find_if(validated.begin(), validated.end(), match) == validated.end()) {
                return false;
            }
        }
        return true;
    };

    GameState edgeState;
    edgeState.board[2][4] = Piece{Color::Red, 1};
    edgeState.board[4][2] = Piece{Color::Red, 3};
    edgeState.board[1][1] = Piece{Color::Red, 6};
    edgeState.board[0][2] = Piece{Color::Blue, 2};
    edgeState.board[2][0] = Piece{Color::Blue, 5};
    for (const Board& b : {*board, edgeState.board}) {
        for (Color turn : {Color::Red, Color::Blue}) {
            for (Phase phase : {Phase::NeedRoll, Phase::NeedMove, Phase::Finished}) {
                for (int dice : {0, 1, 2, 4, 6, 7}) {
                    GameState s;
                    s.board = b;
                    s.turn = turn;
                    s.phase = phase;
                    if (dice >= 1 && dice <= 6) s.dice = dice;
                    else if (phase == Phase::NeedMove) s.dice = dice;
                    if (!checkLegalMovesMatchValidate(s)) {
                        std::cerr << "generateLegalMoves diverged from validateMove\n";
                        return 1;
                    }
                }
            }
        }
    }
    return 0;
}
