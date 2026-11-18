#include "einstein/dice.h"
#include "einstein/game_controller.h"
#include "einstein/rules.h"

#include <iostream>

int main() {
    using namespace einstein;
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
        !session.game || session.game->turn != Color::Red ||
        session.game->phase != Phase::NeedRoll || session.game->dice || session.game->winner) {
        return 1;
    }
    if (startNewGame(session, Color::Red, Layout{}, orderedLayout) ||
        !session.game || session.human != Color::Blue) {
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
