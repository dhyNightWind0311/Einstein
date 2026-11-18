#pragma once

#include "einstein/types.h"

#include <vector>

namespace einstein {

inline constexpr Layout orderedLayout{1, 2, 3, 4, 5, 6};
std::optional<Board> initializeBoard(const Layout& red, const Layout& blue);

std::vector<int> getSelectablePieces(const Board& board, Color color, int dice);

}  // namespace einstein
