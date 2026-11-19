#include "einstein/console_ui.h"
#include "einstein/game_controller.h"

#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using namespace einstein;

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

bool hasPiece(const std::optional<Piece>& cell, Color color, int number) {
    return cell && cell->color == color && cell->number == number;
}

void testInput() {
    const auto parsed = parseMove("  2 1\t3  5 ");
    const auto* move = std::get_if<Move>(&parsed);
    require(move && move->from.x == 1 && move->from.y == 0 &&
            move->to.x == 2 && move->to.y == 4, "Coordinate conversion");
    for (const char* line : {"", "2 1 3", "2 1 3 2 5", "2 1 3 2abc", "0 1 3 2", "2 1 6 2"}) {
        const auto result = parseMove(line);
        const auto* error = std::get_if<std::string>(&result);
        require(error && !error->empty(), std::string("Expected input error for: ") + line);
    }
    std::istringstream input("4\n6\n");
    std::ostringstream output;
    require(promptPieceNumber(input, output, {3, 6}) == 6, "Retry with the other eligible piece");
    require(!promptPieceNumber(input, output, {3, 6}), "EOF while choosing a piece");
}

void testValidation() {
    GameState game;
    game.phase = Phase::NeedMove;
    game.dice = 4;
    // Missing 4: only 3 and 6 may move.
    for (Color color : {Color::Red, Color::Blue}) {
        game.turn = color;
        game.board[2][2] = Piece{color, 3};
        game.board[2][1] = Piece{color, 6};
        game.board[1][1] = Piece{color, 1};
        game.board[3][1] = Piece{color == Color::Red ? Color::Blue : Color::Red, 4};
        const int step = color == Color::Red ? 1 : -1;
        for (int y = 0; y < boardSize; ++y) {
            for (int x = 0; x < boardSize; ++x) {
                const bool expected = (x == 2 + step && y == 2) ||
                                      (x == 2 && y == 2 + step) ||
                                      (x == 2 + step && y == 2 + step);
                require(!validateMove(game, {{2, 2}, {x, y}}) == expected, "Direction or distance");
            }
        }
        require(!validateMove(game, {{1, 2}, {1, 2 + step}}), "Upper candidate");
        for (Move invalid : {Move{{1, 1}, {1, 1 + step}}, Move{{1, 3}, {1, 3 + step}},
                             Move{{0, 0}, {1, 1}}, Move{{-1, 2}, {0, 2}}, Move{{2, 2}, {5, 2}}}) {
            require(validateMove(game, invalid).has_value(), "Ineligible piece, origin or destination");
        }
    }
}

void testCapturesAndWins() {
    struct Case {
        const char* name;
        Color mover;
        Position from;
        Position to;
        std::optional<Piece> target;
        bool anotherOpponent;
        bool wins;
    };
    const Case cases[] = {
        {"Empty landing in enemy region", Color::Red, {2, 3}, {3, 3}, {}, true, false},
        {"Own capture", Color::Red, {1, 0}, {1, 1}, Piece{Color::Red, 5}, true, false},
        {"Opponent capture", Color::Blue, {2, 3}, {1, 2}, Piece{Color::Red, 3}, true, false},
        {"Last enemy", Color::Red, {1, 2}, {2, 2}, Piece{Color::Blue, 4}, false, true},
        {"Red goal", Color::Red, {3, 3}, {4, 4}, {}, true, true},
        {"Blue goal", Color::Blue, {1, 1}, {0, 0}, {}, true, true},
    };
    for (const auto& c : cases) {
        const Color opponent = c.mover == Color::Red ? Color::Blue : Color::Red;
        GameState game;
        game.turn = c.mover;
        game.phase = Phase::NeedMove;
        game.dice = 2;
        game.board[c.from.y][c.from.x] = Piece{c.mover, 2};
        game.board[c.to.y][c.to.x] = c.target;
        if (c.anotherOpponent) game.board[4][0] = Piece{opponent, 6};

        const auto result = applyMove(game, {c.from, c.to});
        const auto* applied = std::get_if<AppliedMove>(&result);
        require(applied != nullptr, c.name);
        const auto& next = applied->next;
        require(!next.board[c.from.y][c.from.x] && hasPiece(next.board[c.to.y][c.to.x], c.mover, 2), c.name);
        require(applied->captured.has_value() == c.target.has_value(), c.name);
        if (c.target) require(hasPiece(applied->captured, c.target->color, c.target->number), c.name);
        require(!next.dice && next.turn == (c.wins ? c.mover : opponent), c.name);
        require(next.phase == (c.wins ? Phase::Finished : Phase::NeedRoll), c.name);
        require(next.winner == (c.wins ? std::optional<Color>{c.mover} : std::nullopt), c.name);
        require(hasPiece(game.board[c.from.y][c.from.x], c.mover, 2) && game.dice == 2, c.name);
        if (c.wins) {
            require(std::holds_alternative<std::string>(applyMove(next, {c.from, c.to})), c.name);
        }
    }
}

void testHumanTurn() {
    Session session;
    const Move legal{{1, 0}, {2, 1}};
    require(std::holds_alternative<std::string>(submitHumanMove(session, legal)), "No session");
    require(startNewGame(session, Color::Red, orderedLayout, orderedLayout), "Start red");
    require(std::holds_alternative<std::string>(submitHumanMove(session, legal)), "Move before roll");
    int rolls = 0;
    const auto fixed = [&rolls] { ++rolls; return 2; };
    require(rollIfNeeded(session, fixed) == 2, "First roll");
    const auto invalid = submitHumanMove(session, {{1, 0}, {0, 0}});
    require(std::holds_alternative<std::string>(invalid), "Illegal human move");
    require(session.game->phase == Phase::NeedMove && session.game->turn == Color::Red &&
            session.game->dice == 2 && !session.game->winner &&
            hasPiece(session.game->board[0][0], Color::Red, 1) &&
            hasPiece(session.game->board[0][1], Color::Red, 2), "Rejected move changed game");
    require(rollIfNeeded(session, fixed) == 2 && rolls == 1, "Rerolled on retry");
    require(std::holds_alternative<AppliedMove>(submitHumanMove(session, legal)), "Retry legal move");
    require(!session.game->board[0][1] && hasPiece(session.game->board[1][2], Color::Red, 2) &&
            session.game->turn == Color::Blue && session.game->phase == Phase::NeedRoll &&
            !session.game->dice, "Controller did not commit move");
    require(rollIfNeeded(session, fixed) == 2, "Blue roll");
    const Move blueMove{{3, 4}, {2, 3}};
    require(std::holds_alternative<std::string>(submitHumanMove(session, blueMove)), "Moved for AI");
    session.human = Color::Blue;
    require(std::holds_alternative<AppliedMove>(submitHumanMove(session, blueMove)), "Blue human move");
}
}  // namespace

int main() {
    try {
        testInput();
        testValidation();
        testCapturesAndWins();
        testHumanTurn();
    } catch (const std::runtime_error& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
