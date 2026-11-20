#pragma once

#include <array>
#include <optional>

namespace einstein {

enum class Color { Red, Blue };
enum class Phase { NeedRoll, NeedMove, Finished };

struct Position {
    int x;
    int y;
};

struct Piece {
    Color color;
    int number;
};

struct Move {
    Position from;
    Position to;
};

inline constexpr int boardSize = 5;
using Layout = std::array<int, 6>;
using Board = std::array<std::array<std::optional<Piece>, boardSize>, boardSize>;

struct GameState {
    Board board{};
    Color turn = Color::Red;
    Phase phase = Phase::NeedRoll;
    std::optional<int> dice;
    std::optional<Color> winner;
};

struct Session {
    std::optional<GameState> game;
    Color human = Color::Red;
    std::optional<int> selectedPiece = std::nullopt;
};

}  // namespace einstein
