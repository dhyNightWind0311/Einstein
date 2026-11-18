#include "einstein/ai.h"

namespace einstein {

std::optional<Move> chooseRandomMove(const std::vector<Move>& legalMoves, std::mt19937& engine) {
    if (legalMoves.empty()) {
        return std::nullopt;
    }
    std::uniform_int_distribution<std::size_t> index(0, legalMoves.size() - 1);
    return legalMoves[index(engine)];
}

}  // namespace einstein
