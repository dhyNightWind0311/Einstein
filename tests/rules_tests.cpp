#include "einstein/rules.h"

int main() {
    using namespace einstein;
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
    return 0;
}
