#include "einstein/dice.h"

namespace einstein {

int rollDie(std::mt19937& engine) {
    return std::uniform_int_distribution<int>{1, 6}(engine);
}

}  // namespace einstein
