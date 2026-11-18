#pragma once

#include "einstein/types.h"

#include <random>
#include <vector>

namespace einstein {

// Input is the move list produced by the rules for the current roll.
std::optional<Move> chooseRandomMove(const std::vector<Move>& legalMoves, std::mt19937& engine);

}  // namespace einstein
