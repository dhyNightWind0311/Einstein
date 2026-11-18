#include "einstein/evaluation.h"

#include <algorithm>
#include <cstdlib>

namespace einstein {

int distanceToGoal(Position position, Color color) {
    const int goal = color == Color::Red ? boardSize - 1 : 0;
    return std::max(std::abs(goal - position.x), std::abs(goal - position.y));
}

}  // namespace einstein
