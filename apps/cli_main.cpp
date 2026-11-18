#include "einstein/console_ui.h"
#include "einstein/game_controller.h"
#include "einstein/rules.h"

#include <iostream>

int main() {
    using namespace einstein;
    Session session;
    if (!startNewGame(session, Color::Red, orderedLayout, orderedLayout)) {
        return 1;
    }
    std::cout << "初始棋盘预览（顺序布阵）\n人员执红，AI 执蓝。红方先手，等待掷骰。\n";
    renderBoard(std::cout, session.game->board);
}
