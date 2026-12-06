#include "einstein/dice.h"
#include "einstein/game_controller.h"
#include "einstein/rules.h"

#include <iostream>
#include <vector>

namespace {
bool testAiTurn() {
    using namespace einstein;
    Session session;
    int rolls = 0;
    int choices = 0;
    const auto nextRoll = [&] { ++rolls; return 2; };
    const auto choose = [&](const GameState& game, Difficulty difficulty) -> std::optional<Move> {
        ++choices;
        if (game.dice != 2 || difficulty != Difficulty::Hard) return std::nullopt;
        return Move{{1, 0}, {2, 0}};
    };
    const auto rejected = [&] {
        return std::holds_alternative<std::string>(playAiTurn(session, nextRoll, choose));
    };
    if (!rejected() || !startNewGame(session, Color::Red, orderedLayout, orderedLayout, Difficulty::Hard) ||
        !rejected() || choices != 0 || rolls != 0) return false;

    session.human = Color::Blue;
    const auto illegal = [](const GameState&, Difficulty) { return Move{{-1, 0}, {2, 0}}; };
    if (!std::holds_alternative<std::string>(playAiTurn(session, nextRoll, illegal)) ||
        session.game->phase != Phase::NeedMove || session.game->dice != 2 ||
        session.game->turn != Color::Red || rolls != 1) return false;

    const auto result = playAiTurn(session, nextRoll, choose);
    const auto* turn = std::get_if<AiTurnApplied>(&result);
    if (!turn || choices != 1 || rolls != 1 || turn->dice != 2 || turn->candidates != std::vector<int>{2} ||
        turn->movedPiece.number != 2 ||
        turn->movedPiece.color != Color::Red || !turn->applied.captured ||
        turn->applied.captured->number != 3 || session.game->board[0][1] ||
        !session.game->board[0][2] || session.game->board[0][2]->number != 2 ||
        session.game->phase != Phase::NeedRoll || session.game->turn != Color::Blue || session.game->dice) return false;

    session.game->phase = Phase::Finished;
    session.game->turn = Color::Red;
    session.game->winner = Color::Red;
    return rejected() && choices == 1 && rolls == 1;
}
}

int main() {
    using namespace einstein;
    if (!testAiTurn()) {
        std::cerr << "AI turn guards, retry or move commit failed\n";
        return 1;
    }
    Session session;
    int calls = 0;
    const auto fixedRoll = [&calls]() {
        ++calls;
        return 4;
    };
    if (rollIfNeeded(session, fixedRoll) || calls != 0) {
        std::cerr << "Dice rolled without a game\n";
        return 1;
    }
    if (!startNewGame(session, Color::Blue, orderedLayout, orderedLayout) ||
        !session.game || session.human != Color::Blue ||
        session.difficulty != Difficulty::Normal ||
        session.game->turn != Color::Red ||
        session.game->phase != Phase::NeedRoll || session.game->dice || session.game->winner) {
        return 1;
    }
    if (!startNewGame(session, Color::Blue, orderedLayout, orderedLayout, Difficulty::Hard) ||
        !session.game || session.difficulty != Difficulty::Hard) {
        return 1;
    }
    if (startNewGame(session, Color::Red, Layout{}, orderedLayout, Difficulty::Easy) ||
        !session.game || session.human != Color::Blue ||
        session.difficulty != Difficulty::Hard) {
        return 1;
    }
    for (int invalid : {0, 7}) {
        if (rollIfNeeded(session, [invalid]() { return invalid; }) ||
            session.game->phase != Phase::NeedRoll || session.game->dice) {
            std::cerr << "An invalid roll changed the turn state\n";
            return 1;
        }
    }
    const auto first = rollIfNeeded(session, fixedRoll);
    const auto repeated = rollIfNeeded(session, fixedRoll);
    if (first != 4 || repeated != 4 || calls != 1 || session.game->dice != 4 ||
        session.game->phase != Phase::NeedMove || session.game->turn != Color::Red) {
        std::cerr << "The same turn should use a single roll\n";
        return 1;
    }
    session.game->phase = Phase::Finished;
    session.game->winner = Color::Red;
    session.game->dice.reset();
    if (rollIfNeeded(session, fixedRoll) || calls != 1) {
        std::cerr << "Dice rolled after the game finished\n";
        return 1;
    }
    std::mt19937 engine(17);
    for (int i = 0; i < 128; ++i) {
        const int roll = rollDice(engine);
        if (roll < 1 || roll > 6) {
            return 1;
        }
    }
    return 0;
}
