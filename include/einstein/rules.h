#pragma once

#include "einstein/types.h"

#include <vector>
#include <string>
#include <optional>
#include <variant>
#include <random>


namespace einstein {

inline constexpr Layout orderedLayout{1, 2, 3, 4, 5, 6};
Layout sampleLayout(std::mt19937& layoutEngine);
std::optional<Board> initializeBoard(const Layout& red, const Layout& blue);

std::vector<int> getSelectablePieces(const Board& board, Color color, int dice);
std::optional<std::string> validateMove(const GameState& game, const Move& move);
std::vector<Move> generateLegalMoves(const GameState& game);

struct AppliedMove {
    GameState next;
    std::optional<Piece> captured;
};

using MoveResult = std::variant<AppliedMove, std::string>;

std::optional<Color> checkWinner(const Board& board, Color mover);
MoveResult applyMove(const GameState& game, const Move& move);

}  // namespace einstein
