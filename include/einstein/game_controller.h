#pragma once

#include "einstein/types.h"
#include "einstein/rules.h"

#include <functional>
#include <vector>


namespace einstein {

bool startNewGame(Session& session, Color human,
                  const Layout& red, const Layout& blue,
                  Difficulty difficulty = Difficulty::Normal);
std::optional<int> rollIfNeeded(Session& session, const std::function<int()>& nextRoll);

MoveResult submitHumanMove(Session& session, const Move& move);

struct AiTurnApplied {
    int dice;
    Piece movedPiece;
    Move move;
    AppliedMove applied;
    std::vector<int> candidates;
};

using AiMoveChooser = std::function<std::optional<Move>(const GameState&, Difficulty)>;
using AiTurnResult = std::variant<AiTurnApplied, std::string>;

AiTurnResult playAiTurn(Session& session, const std::function<int()>& nextRoll,
                        const AiMoveChooser& chooseAiMove);

}  // namespace einstein
