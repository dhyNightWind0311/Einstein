#include "einstein/ai.h"
#include "einstein/evaluation.h"

int main() {
    using namespace einstein;
    std::mt19937 engine(42);
    if (chooseRandomMove({}, engine) ||
        distanceToGoal({1, 3}, Color::Red) != 3 ||
        distanceToGoal({0, 2}, Color::Blue) != 2) {
        return 1;
    }
    const auto move = chooseRandomMove({Move{{1, 1}, {2, 1}}}, engine);
    return move && move->from.x == 1 && move->from.y == 1 &&
           move->to.x == 2 && move->to.y == 1 ? 0 : 1;
}
