#include "einstein/dice.h"
#include "einstein/game_controller.h"
#include "einstein/rules.h"

int main() {
    using namespace einstein;
    Session session;
    if (!startNewGame(session, Color::Blue, orderedLayout, orderedLayout) ||
        !session.game || session.game->turn != Color::Red ||
        session.game->phase != Phase::NeedRoll || session.game->dice || session.game->winner) {
        return 1;
    }
    if (startNewGame(session, Color::Red, Layout{}, orderedLayout) ||
        !session.game || session.human != Color::Blue) {
        return 1;
    }
    std::mt19937 engine(17);
    for (int i = 0; i < 128; ++i) {
        const int roll = rollDie(engine);
        if (roll < 1 || roll > 6) {
            return 1;
        }
    }
    return 0;
}
