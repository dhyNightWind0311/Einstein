#pragma once

#include "einstein/types.h"

#include <iosfwd>
#include <vector>
#include <string>
#include <variant>

namespace einstein {

void renderBoard(std::ostream& output, const Board& board);

std::optional<Color> promptHumanColor(std::istream& input, std::ostream& output);
void showTurn(std::ostream& output, Session& session);

std::optional<int> promptPieceNumber(std::istream& input, 
                                     std::ostream& output,
                                     const std::vector<int>& candidates);

std::variant<Move, std::string> parseMove(const std::string& line);

}  // namespace einstein
