#include "einstein/game_controller.h"
#include "einstein/rules.h"

namespace einstein {

bool startNewGame(Session& session, Color human, const Layout& red, const Layout& blue) {
    const auto board = initializeBoard(red, blue);
    if (!board) {
        return false;
    }
    GameState game;
    game.board = *board;
    session = Session{game, human};
    return true;
}

}  // namespace einstein
