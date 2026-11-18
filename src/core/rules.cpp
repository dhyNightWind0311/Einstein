#include "einstein/rules.h"

#include <algorithm>

namespace einstein {

std::optional<Board> initializeBoard(const Layout& red, const Layout& blue) {
    if (!std::is_permutation(red.begin(), red.end(), orderedLayout.begin()) ||
        !std::is_permutation(blue.begin(), blue.end(), orderedLayout.begin())) {
        return std::nullopt;
    }

    constexpr std::array<Position, 6> redStart{{
        {0, 0}, {1, 0}, {2, 0}, {0, 1}, {1, 1}, {0, 2}
    }};
    Board board{};
    for (std::size_t i = 0; i < redStart.size(); ++i) {
        const auto [x, y] = redStart[i];
        board[y][x] = Piece{Color::Red, red[i]};
        board[boardSize - 1 - y][boardSize - 1 - x] = Piece{Color::Blue, blue[i]};
    }
    return board;
}

std::vector<int> getSelectablePieces(const Board& board, Color color, int dice) {
    if (dice < 1 || dice > 6) return {};
    int lower = 0;
    int upper = 7;

    for (const auto& row : board) {
        for (const auto& cell : row) {
            if (!cell || cell->color != color) continue;
            const int number = cell->number;
            if (number == dice) return {number};
            if (number < dice && number > lower) lower = number;
            if (number > dice && number < upper) upper = number;
        }
    }

    std::vector<int> candidates;
    if (lower > 0) candidates.push_back(lower);
    if (upper < 7) candidates.push_back(upper);
    return candidates;
}

}  // namespace einstein
