#include "einstein/console_ui.h"
#include "einstein/game_controller.h"
#include "einstein/rules.h"
#include "einstein/dice.h"

#include <iostream>
#include <random>


int main() {
    using namespace einstein;
    Session session;
    const auto human = promptHumanColor(std::cin, std::cout);
    if (!human) return 0;

    if (!startNewGame(session, *human, orderedLayout, orderedLayout)) {
        std::cerr << "Cannot start new game: the layout is invalid.\n";
        return 1;
    }
    std::cout << "\nNew game (ordered layout)\n";
    if (session.human == Color::Red) {
        std::cout << "You: Red (R)    AI: Blue (B)\n";
    } else {
        std::cout << "You: Blue (B)    AI: Red (R)\n";
    }
    renderBoard(std::cout, session.game->board);
    showTurn(std::cout, session);

    std::mt19937 diceEngine(std::random_device{}());
    const auto dice = rollIfNeeded(session, [&diceEngine]() {
        return rollDice(diceEngine);
    });
    if (!dice) {
        std::cerr << "No active roll for this turn.\n";
        return 1;
    }

    const GameState& game = *session.game;
    const auto candidates = getSelectablePieces(game.board, game.turn, *dice);
    if (candidates.empty()) {
        std::cerr << "No selectable piece in an active game.\n";
        return 1;
    }

    std::cout << "Dice: " << *dice << "\nAvailable:";
    for (int number : candidates) std::cout << ' ' << number;
    std::cout << '\n';

    const bool humanToMove = (game.turn == session.human);
    int selected;

    if (humanToMove) {
        const auto choice = promptPieceNumber(std::cin, std::cout, candidates);
        if (!choice) return 0;
        selected = *choice;
    } else {
        selected = candidates.front();
    }

    const char prefix = (game.turn == Color::Red ? 'R' : 'B');
    std::cout << (humanToMove ? "You chose " : "AI chose ")
              << prefix << selected << '\n';
        
    if (humanToMove) {
        std::string line;
        while (true) {
            std::cout << "Enter x1 y1 x2 y2: ";
            if (!std::getline(std::cin, line)) return 0;

            const auto parsed = parseMove(line);
            if (const auto* error = std::get_if<std::string>(&parsed)) {
                std::cout << *error << '\n';
                continue;
            }

            const Move move = std::get<Move>(parsed);
            const auto& origin = session.game->board[move.from.y][move.from.x];
            if (origin && origin->color == session.human && origin->number != selected) {
                std::cout << "Choose the starting square of " << prefix << selected << ".\n";
                continue;
            }

            const auto result = submitHumanMove(session, move);
            if (const auto* error = std::get_if<std::string>(&result)) {
                std::cout << *error << '\n';
                continue;
            }

            const auto& applied = std::get<AppliedMove>(result);
            if (applied.captured) {
                const Piece piece = *applied.captured;
                std::cout << "Captured " << (piece.color == Color::Red ? 'R' : 'B') << piece.number << '\n';
            }
            renderBoard(std::cout, session.game->board);
            if (session.game->winner) {
                std::cout << (*session.game->winner == Color::Red ? "Red" : "Blue") << " wins!\n";
            } else {
                showTurn(std::cout, session);
            }
            break;
        }
    }
}
