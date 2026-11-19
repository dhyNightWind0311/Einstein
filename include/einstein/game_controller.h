#pragma once

#include "einstein/types.h"
#include "einstein/rules.h"

#include <functional>

namespace einstein {

bool startNewGame(Session& session, Color human, const Layout& red, const Layout& blue);
std::optional<int> rollIfNeeded(Session& session, const std::function<int()>& nextRoll);

MoveResult submitHumanMove(Session& session, const Move& move);

}  // namespace einstein
