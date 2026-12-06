#include "einstein/rules.h"

#include <algorithm>

namespace einstein {

Layout sampleLayout(std::mt19937& layoutEngine) {
    Layout layout = orderedLayout;
    std::shuffle(layout.begin(), layout.end(), layoutEngine);
    return layout;
}

std::optional<Board> initializeBoard(const Layout& red, const Layout& blue) {
    if (!std::is_permutation(red.begin(), red.end(), orderedLayout.begin()) ||
        !std::is_permutation(blue.begin(), blue.end(), orderedLayout.begin())) {
        return std::nullopt;
    }

    constexpr std::array<Position, 6> redStart{{
        {0, 0}, {1, 0}, {2, 0}, {0, 1}, {1, 1}, {0, 2}
    }};
    Board board{};
    for (std::size_t i = 0; i < redStart.size(); ++i) {
        const auto [x, y] = redStart[i];
        board[y][x] = Piece{Color::Red, red[i]};
        board[boardSize - 1 - y][boardSize - 1 - x] = Piece{Color::Blue, blue[i]};
    }
    return board;
}

std::vector<int> getSelectablePieces(const Board& board, Color color, int dice) {
    if (dice < 1 || dice > 6) return {};
    int lower = 0;
    int upper = 7;

    for (const auto& row : board) {
        for (const auto& cell : row) {
            if (!cell || cell->color != color) continue;
            const int number = cell->number;
            if (number == dice) return {number};
            if (number < dice && number > lower) lower = number;
            if (number > dice && number < upper) upper = number;
        }
    }

    std::vector<int> candidates;
    if (lower > 0) candidates.push_back(lower);
    if (upper < 7) candidates.push_back(upper);
    return candidates;
}

std::optional<std::string> validateMove(const GameState& game, const Move& move) {
    const Position& from = move.from;
    const Position& to = move.to;

    if (game.phase != Phase::NeedMove) {
        return "You cannot move in this phase.";
    }
    if (!game.dice || *game.dice < 1 || *game.dice > 6) {
        return "This turn requires a dice roll from 1 to 6.";
    }
    if (!(0 <= from.x && from.x < boardSize) || !(0 <= from.y && from.y < boardSize) ||
        !(0 <= to.x && to.x < boardSize) || !(0 <= to.y && to.y < boardSize)) {
        return "The starting or destination square is outside the board.";
    }
    const auto& selected = game.board[from.y][from.x];
    if (!selected) {
        return "The starting square is empty.";
    }
    if (selected->color != game.turn) {
        return "You cannot select your opponent's piece.";
    }

    const auto candidates = getSelectablePieces(game.board, game.turn, *game.dice);
    if (std::find(candidates.begin(), candidates.end(), selected->number) == candidates.end()) {
        return "This piece cannot move with the current dice roll.";
    }

    const int dx = to.x - from.x;
    const int dy = to.y - from.y;
    const int step = game.turn == Color::Red ? 1 : -1;
    if ((dx == step && dy == 0) || (dx == 0 && dy == step) || (dx == step && dy == step)) {
        return std::nullopt;
    }
    return game.turn == Color::Red
        ? "Red must move one square right, down, or diagonally down-right."
        : "Blue must move one square left, up, or diagonally up-left.";
}

std::vector<Move> generateLegalMoves(const GameState& game) {
    if (game.phase != Phase::NeedMove || !game.dice) {
        return {};
    }
    const auto candidates = getSelectablePieces(game.board, game.turn, *game.dice);
    if (candidates.empty()) return {};

    const int step = (game.turn == Color::Red ? 1 : -1);
    const Position directions[] = {{step, 0}, {0, step}, {step, step}};
    std::vector<Move> moves;
    moves.reserve(candidates.size() * 3);

    for (int y = 0; y < boardSize; y++) {
        for (int x = 0; x < boardSize; x++) {
            const auto& piece = game.board[y][x];
            if (!piece || piece->color != game.turn) continue;
            if (std::find(candidates.begin(), candidates.end(), piece->number) == candidates.end()) continue;

            for (const Position& direction : directions) {
                const int nx = x + direction.x;
                const int ny = y + direction.y;
                if (0 <= nx && nx < boardSize && 0 <= ny && ny < boardSize) {
                    moves.push_back(Move{{x, y}, {nx, ny}});
                }
            }
        }
    }
    return moves;
}

std::optional<Color> checkWinner(const Board& board, Color mover) {
    const int goal = (mover == Color::Red ? boardSize - 1 : 0);
    const auto& corner = board[goal][goal];
    if (corner && corner->color == mover) return mover;

    for (const auto& row : board) {
        for (const auto& cell : row) {
            if (cell && cell->color != mover) {
                return std::nullopt;
            }
        }
    }
    return mover;
}

MoveResult applyMove(const GameState& game, const Move& move) {
    if (auto error = validateMove(game, move)) {
        return *error;
    }

    GameState next = game;
    auto& from = next.board[move.from.y][move.from.x];
    auto& to = next.board[move.to.y][move.to.x];

    const auto captured = to;
    to = from;
    from.reset();

    next.winner = checkWinner(next.board, game.turn);
    next.dice.reset();

    if (next.winner) {
        next.phase = Phase::Finished;
    } else {
        next.turn = (game.turn == Color::Red ? Color::Blue : Color::Red);
        next.phase = Phase::NeedRoll;
    }
    return AppliedMove{next, captured};
}

}  // namespace einstein
