#include "einstein/game_controller.h"
#include "einstein/rules.h"

namespace einstein {

bool startNewGame(Session& session, Color human,
                  const Layout& red, const Layout& blue, Difficulty difficulty) {
    const auto board = initializeBoard(red, blue);
    if (!board) return false;
    GameState game;
    game.board = *board;
    session = Session{game, human, std::nullopt, difficulty};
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

AiTurnResult playAiTurn(Session& session, const std::function<int()>& nextRoll,
                        const AiMoveChooser& chooseAiMove) {
    if (!session.game) {
        return std::string("No game in progress.");
    }
    if (session.game->phase == Phase::Finished) {
        return std::string("Game is already finished.");
    }
    if (session.game->turn == session.human) {
        return std::string("It is the human player's turn.");
    }

    const auto dice = rollIfNeeded(session, nextRoll);
    if (!dice) {
        return std::string("No valid roll for the computer.");
    }

    const GameState& game = *session.game;
    const auto candidates = getSelectablePieces(game.board, game.turn, *dice);
    const auto move = chooseAiMove(game, session.difficulty);
    if (!move) {
        return std::string("The computer found no legal move.");
    }

    const auto result = applyMove(game, *move);
    if (const auto* error = std::get_if<std::string>(&result)) {
        return *error;
    }

    const auto& applied = std::get<AppliedMove>(result);
    const Piece movedPiece = *game.board[move->from.y][move->from.x];
    session.game = applied.next;
    session.selectedPiece.reset();
    return AiTurnApplied{*dice, movedPiece, *move, applied, candidates};
}

}  // namespace einstein
