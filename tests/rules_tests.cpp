#include "einstein/rules.h"

#include <algorithm>
#include <iostream>
#include <random>
#include <vector>

int main() {
    using namespace einstein;
    std::mt19937 layoutEngine(42);
    std::mt19937 replayEngine(42);
    bool sawShuffledLayout = false;
    for (int i = 0; i < 128; ++i) {
        const Layout layout = sampleLayout(layoutEngine);
        if (!std::is_permutation(layout.begin(), layout.end(), orderedLayout.begin()) ||
            layout != sampleLayout(replayEngine)) {
            std::cerr << "Expected a reproducible permutation of 1 through 6\n";
            return 1;
        }
        if (layout != orderedLayout) sawShuffledLayout = true;
    }
    if (!sawShuffledLayout) {
        std::cerr << "All 128 layouts were ordered\n";
        return 1;
    }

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

    Board position{};
    position[0][0] = Piece{Color::Red, 1};
    position[0][1] = Piece{Color::Red, 3};
    position[0][2] = Piece{Color::Red, 6};
    position[4][4] = Piece{Color::Blue, 4};

    struct SelectionCase {
        Color color;
        int dice;
        std::vector<int> expected;
    };
    const SelectionCase cases[] = {
        {Color::Red, 4, {3, 6}},
        {Color::Red, 2, {1, 3}},
        {Color::Red, 3, {3}},
        {Color::Blue, 4, {4}},
        {Color::Blue, 1, {4}},
        {Color::Blue, 6, {4}},
        {Color::Red, 0, {}},
        {Color::Red, 7, {}}
    };
    for (const auto& test : cases) {
        if (getSelectablePieces(position, test.color, test.dice) != test.expected) {
            std::cerr << "Unexpected candidates for "
                      << (test.color == Color::Red ? "Red" : "Blue")
                      << " with dice " << test.dice << '\n';
            return 1;
        }
    }
    position[4][4].reset();
    if (!getSelectablePieces(position, Color::Blue, 4).empty()) {
        std::cerr << "A side with no pieces should have no candidates\n";
        return 1;
    }
    return 0;
}
