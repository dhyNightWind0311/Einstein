#pragma once

#include "einstein/types.h"

namespace einstein {

int distanceToGoal(Position position, Color color);

struct EvaluationFeatures {
    double expectedProgress = 0.0;
    double threat = 0.0;
    double winInOne = 0.0;
    double material = 0.0;
};

struct EvaluationWeights {
    double expectedProgress = 0.45;
    double threat = 0.25;
    double winInOne = 0.30;
    double material = 0.00;
    double scale = 1.60;
};

EvaluationFeatures extractFeatures(const GameState& game, Color perspective);
double evaluate(const GameState& game, Color perspective, const EvaluationWeights& weights);

}  // namespace einstein
