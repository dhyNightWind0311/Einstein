#include "einstein/evaluation.h"

#include <algorithm>
#include <cstdlib>

#include <array>
#include <cmath>
#include <optional>


namespace einstein {

int distanceToGoal(Position position, Color color) {
    const int goal = color == Color::Red ? boardSize - 1 : 0;
    return std::max(std::abs(goal - position.x), std::abs(goal - position.y));
}


namespace {

using PiecePositions = std::array<std::optional<Position>, 7>;

bool canReachInOne(Position from, Position to, Color side) {
    const int step = (side == Color::Red ? 1 : -1);
    const int dx = to.x - from.x;
    const int dy = to.y - from.y;
    return (dx == step && dy == 0) || (dx == 0 && dy == step) || (dx == step && dy == step);
}

EvaluationFeatures measureSide(const PiecePositions& own, const PiecePositions& enemy, Color side) {
    int enemyCount = 0;
    Position lastEnemy{};
    for (int i = 1; i <= 6; i++) {
        if (enemy[i]) {
            ++enemyCount;
            lastEnemy = *enemy[i];
        }
    }

    std::array<bool, 7> canWin{};
    std::array<double, 7> probability{};
    int ownCount = 0;

    for (int i = 1; i <= 6; i++) {
        if (!own[i]) continue;
        ++ownCount;
        canWin[i] = distanceToGoal(*own[i], side) == 1 ||
                    (enemyCount == 1 && canReachInOne(*own[i], lastEnemy, side));
    }
    std::array<int, 7> upper{};
    int nearest = 0;
    for (int i = 6; i >= 1; i--) {
        if (own[i]) nearest = i;
        upper[i] = nearest;
    }

    int lower = 0;
    int winningFaces = 0;
    for (int i = 1; i <= 6; i++) {
        if (own[i]) {
            lower = i;
            probability[i] += 1.0 / 6.0;
            if (canWin[i]) ++winningFaces;
            continue;
        }
        const int higher = upper[i];
        if (lower == 0 && higher == 0) continue;

        if (lower != 0 && higher != 0) {
            probability[lower] += 1.0 / 12.0;
            probability[higher] += 1.0 / 12.0;
        } else {
            const int only = (lower != 0 ? lower : higher);
            probability[only] += 1.0 / 6.0;
        }

        if (canWin[lower] || canWin[higher]) ++winningFaces;
    }

    EvaluationFeatures result;
    result.winInOne = winningFaces / 6.0;
    result.material = ownCount / 6.0;

    for (int i = 1; i <= 6; ++i) {
        if (!own[i]) continue;
        const double progress = 1.0 - distanceToGoal(*own[i], side) / static_cast<double>(boardSize - 1);

        result.expectedProgress += probability[i] * progress;
        const double threat = progress * progress * (0.5 + 0.5 * probability[i]);
        result.threat = std::max(result.threat, threat);
    }
    return result;
}

}  // namespace


EvaluationFeatures extractFeatures(const GameState& game, Color perspective) {
    PiecePositions mine{};
    PiecePositions theirs{};

    for (int y = 0; y < boardSize; y++) {
        for (int x = 0; x < boardSize; x++) {
            const auto& cell = game.board[y][x];
            if (!cell) continue;

            auto& positions = (cell->color == perspective ? mine : theirs);
            positions[cell->number] = Position{x, y};
        }
    }

    const Color opponent = (perspective == Color::Red ? Color::Blue : Color::Red);
    const auto us = measureSide(mine, theirs, perspective);
    const auto them = measureSide(theirs, mine, opponent);

    return {
        us.expectedProgress - them.expectedProgress,
        us.threat - them.threat,
        us.winInOne - them.winInOne,
        us.material - them.material
    };
}

double evaluate(const GameState& game, Color perspective, const EvaluationWeights& weights) {
    if (game.winner) {
        return *game.winner == perspective ? 1.0 : -1.0;
    }

    const auto f = extractFeatures(game, perspective);
    const double score = weights.expectedProgress * f.expectedProgress
                       + weights.threat * f.threat
                       + weights.winInOne * f.winInOne
                       + weights.material * f.material;
    return std::tanh(weights.scale * score);
}

}  // namespace einstein
