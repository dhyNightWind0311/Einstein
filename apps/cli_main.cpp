#include "einstein/console_ui.h"
#include "einstein/game_controller.h"
#include "einstein/rules.h"
#include "einstein/dice.h"
#include "einstein/ai.h"

#include <iostream>
#include <random>


int main() {
    using namespace einstein;
    Session session;
    std::mt19937 diceEngine(std::random_device{}());
    std::mt19937 layoutEngine(std::random_device{}());
    std::mt19937 aiEngine(std::random_device{}());

    return runConsole(
        std::cin, std::cout, session,
        [&diceEngine] { return rollDice(diceEngine); },
        "saves/game.txt",
        [&layoutEngine] { return sampleLayout(layoutEngine); },
        [&aiEngine](const GameState& game, Difficulty difficulty) {
            const auto config = makeAiConfig(difficulty);
            return chooseMove(game, config, aiEngine);
        }
    );
}
