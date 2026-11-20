#include "einstein/game_controller.h"
#include "einstein/rules.h"

namespace einstein {

bool startNewGame(Session& session, Color human, const Layout& red, const Layout& blue) {
    const auto board = initializeBoard(red, blue);
    if (!board) return false;
    GameState game;
    game.board = *board;
    session = Session{game, human};
    return true;
}

std::optional<int> rollIfNeeded(Session& session, const std::function<int()>& nextRoll) {
    if (!session.game) return std::nullopt;
    GameState& game = *session.game;
    if (game.phase == Phase::Finished) return std::nullopt;
    if (game.phase == Phase::NeedMove) return game.dice;

    const int value = nextRoll();
    if (value < 1 || value > 6) return std::nullopt;
    game.dice = value;
    game.phase = Phase::NeedMove;
    return value;
}

MoveResult submitHumanMove(Session& session, const Move& move) {
    if (!session.game) {
        return std::string("No game in progress.");
    }
    if (session.game->turn != session.human) {
        return std::string("It is not your turn.");
    }

    auto result = applyMove(*session.game, move);
    if (const auto* applied = std::get_if<AppliedMove>(&result)) {
        session.game = applied->next;
        session.selectedPiece.reset();
    }
    return result;
}

}  // namespace einstein
