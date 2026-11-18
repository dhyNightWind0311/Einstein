#include "einstein/console_ui.h"

#include <ostream>

namespace einstein {

void renderBoard(std::ostream& output, const Board& board) {
    output << "y/x  1  2  3  4  5\n";
    for (int y = 0; y < boardSize; ++y) {
        output << ' ' << y + 1 << ' ';
        for (const auto& cell : board[y]) {
            if (cell) {
                output << ' ' << (cell->color == Color::Red ? 'R' : 'B') << cell->number;
            } else {
                output << "  .";
            }
        }
        output << '\n';
    }
}

}  // namespace einstein
