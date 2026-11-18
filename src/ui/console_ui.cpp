#include "einstein/console_ui.h"

#include <ostream>
#include <istream>
#include <string>

namespace einstein {

void renderBoard(std::ostream& output, const Board& board) {
    output << "y\\x  ";
    for (int x = 0; x < boardSize; ++x) {
        output << ' ' << x + 1 << "   ";
    }
    output << '\n';
    std::string border = "    +";
    for (int x = 0; x < boardSize; ++x) {
        border += "----+";
    }
    output << border << '\n';
    for (int y = 0; y < boardSize; ++y) {
        output << "  " << y + 1 << " |";
        for (int x = 0; x < boardSize; ++x) {
            const auto& cell = board[y][x];
            if (cell) {
                const char color = (cell->color == Color::Red ? 'R' : 'B');
                output << ' ' << color << cell->number << " |";
            } else {
                output << "  . |";
            }
        }
        output << '\n' << border << '\n';
    }
}

std::optional<Color> promptHumanColor(std::istream& input, std::ostream& output) {
    std::string line;
    while (true) {
        output << "Choose your color (1 for Red, 2 for Blue): ";
        if (!std::getline(input, line)) {
            return std::nullopt;
        }
        if (line == "1") return Color::Red;
        if (line == "2") return Color::Blue;
        output << "Invalid input. Please enter 1 or 2.\n";
    }
}

void showTurn(std::ostream& output, Session& session) {
    if (!session.game) {
        output << "No game in progress.\n";
        return;
    }
    const Color turn = session.game->turn;
    const bool humanToMove = (turn == session.human);
    output << (humanToMove ? "Your turn" : "AI's turn") << " (" 
           << (turn == Color::Red ? "Red" : "Blue") << ")\n";
}

std::optional<int> promptPieceNumber(std::istream& input,
                                     std::ostream& output, 
                                     const std::vector<int>& candidates) {
    if (candidates.empty()) return std::nullopt;

    std::string line;
    while (true) {
        output << "Choose a piece number: ";
        if (!std::getline(input, line)) {
            return std::nullopt;
        }
        for (int number : candidates) {
            if (line == std::to_string(number)) {
                return number;
            }
        }
        output << "Invalid input. Please choose from: ";
        for (int number : candidates) output << ' ' << number;
        output << '\n';
    }
}

}  // namespace einstein
