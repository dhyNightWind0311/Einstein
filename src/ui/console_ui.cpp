#include "einstein/console_ui.h"
#include "einstein/game_controller.h"
#include "einstein/rules.h"
#include "einstein/storage.h"

#include <iostream>
#include <string>
#include <sstream>
#include <array>

#include <functional>
#include <filesystem>
#include <algorithm>


namespace einstein {

namespace {

std::optional<Layout> parseLayout(const std::string& line) {
    std::istringstream fields(line);
    Layout layout{};
    std::string token;

    for (int& number : layout) {
        if (!(fields >> token)) return std::nullopt;
        if (token.size() != 1 || token[0] < '1' || token[0] > '6') {
            return std::nullopt;
        }
        number = token[0] - '0';
    }

    if (fields >> token) return std::nullopt;
    if (!std::is_permutation(layout.begin(), layout.end(),
                             orderedLayout.begin())) {
        return std::nullopt;
    }
    return layout;
}

void saveAndReport(std::ostream& output, const std::filesystem::path& path, const Session& session) {
    if (auto error = saveSession(path, session)) {
        output << "Save failed: " << *error << '\n';
        return;
    }
    output << "Game saved to " << path << '\n';
}

} // namespace


void renderBoard(std::ostream& output, const Board& board) {
    output << "y\\x  ";
    for (int x = 0; x < boardSize; ++x) {
        output << ' ' << x + 1 << "   ";
    }
    output << '\n';
    std::string border = "    +";
    for (int x = 0; x < boardSize; ++x) {
        border += "----+";
    }
    output << border << '\n';
    for (int y = 0; y < boardSize; ++y) {
        output << "  " << y + 1 << " |";
        for (int x = 0; x < boardSize; ++x) {
            const auto& cell = board[y][x];
            if (cell) {
                const char color = (cell->color == Color::Red ? 'R' : 'B');
                output << ' ' << color << cell->number << " |";
            } else {
                output << "  . |";
            }
        }
        output << '\n' << border << '\n';
    }
}

std::optional<Color> promptHumanColor(std::istream& input, std::ostream& output) {
    std::string line;
    while (true) {
        output << "Choose your color (1 for Red, 2 for Blue): ";
        if (!std::getline(input, line)) {
            return std::nullopt;
        }
        if (line == "1") return Color::Red;
        if (line == "2") return Color::Blue;
        output << "Invalid input. Please enter 1 or 2.\n";
    }
}

std::variant<Layout, PlayExit> promptLayout(std::istream& input,
                                            std::ostream& output,
                                            Color color,
                                            const std::function<Layout()>& nextLayout) {
    if (color == Color::Red) {
        output << "Red starting squares, in order:\n"
               << "(1,1) (2,1) (3,1) (1,2) (2,2) (1,3)\n";
    } else {
        output << "Blue starting squares, in order:\n"
               << "(5,5) (4,5) (3,5) (5,4) (4,4) (5,3)\n";
    }

    std::string line;
    while (true) {
        output << "Enter pieces 1-6 in that order, or type default / random / menu / quit: ";
        if (!std::getline(input, line)) return PlayExit::QuitProgram;
        if (line == "quit") return PlayExit::QuitProgram;
        if (line == "menu") return PlayExit::BackToMenu;
        if (line == "default") return orderedLayout;
        if (line == "random") return nextLayout();

        if (const auto layout = parseLayout(line)) {
            return *layout;
        }
        output << "Invalid layout. Enter each number from 1 to 6 exactly once.\n";
    }
}

void showTurn(std::ostream& output, Session& session) {
    if (!session.game) {
        output << "No game in progress.\n";
        return;
    }
    const Color turn = session.game->turn;
    const bool humanToMove = (turn == session.human);
    output << (humanToMove ? "Your turn" : "AI's turn") << " (" 
           << (turn == Color::Red ? "Red" : "Blue") << ")\n";
}

std::variant<int, PlayExit> promptPieceNumber(std::istream& input,
                                              std::ostream& output, 
                                              const std::vector<int>& candidates,
                                              const std::function<void()>& onSave) {
    if (candidates.empty()) return PlayExit::BackToMenu;

    std::string line;
    while (true) {
        output << "Choose a piece number (menu / save / quit): ";
        if (!std::getline(input, line)) {
            return PlayExit::QuitProgram;
        }
        if (line == "menu") {
            return PlayExit::BackToMenu;
        }
        if (line == "quit") {
            return PlayExit::QuitProgram;
        }
        if (line == "save") {
            onSave();
            continue;
        }

        for (int number : candidates) {
            if (line == std::to_string(number)) {
                return number;
            }
        }
        output << "Invalid input. Please choose from: ";
        for (int number : candidates) output << ' ' << number;
        output << '\n';
    }
}

std::variant<Move, std::string> parseMove(const std::string& line) {
    std::istringstream input(line);
    std::array<int, 4> coords{};
    std::string token;

    for (int& coord : coords) {
        if (!(input >> token)) {
            return std::string("Enter four coordinates: x1 y1 x2 y2.");
        }
        if (token.size() != 1 || token[0] < '1' || token[0] > '5') {
            return std::string("Each coordinate must be a digit from 1 to 5.");
        }
        coord = token[0] - '1';
    }

    if (input >> token) {
        return std::string("Too many values. Enter only x1 y1 x2 y2.");
    }
    return Move{{coords[0], coords[1]}, {coords[2], coords[3]}};
}

std::optional<MenuAction> promptMainMenu(std::istream& input, std::ostream& output) {
    output << "\nEinstein Chess\n"
           << "1. New game\n"
           << "2. Continue game\n"
           << "3. Save game (save)\n"
           << "4. Load game\n"
           << "5. Help\n"
           << "6. Quit (quit)\n";
    
    std::string line;
    while (true) {
        output << "Choose an option (1-6): ";
        if (!std::getline(input, line)) {
            return std::nullopt;
        }
        if (line == "1") return MenuAction::NewGame;
        if (line == "2") return MenuAction::ContinueGame;
        if (line == "3" || line == "save") return MenuAction::SaveGame;
        if (line == "4") return MenuAction::LoadGame;
        if (line == "5") return MenuAction::Help;
        if (line == "6" || line == "quit") return MenuAction::Quit;

        output << "Invalid option. Enter a number from 1 to 6.\n";
    }
}

void printHelp(std::ostream& output) {
    output << "\nHow to play\n"
           << "Red moves first. Each turn uses one roll of a six-sided dice.\n"
           << "If your matching piece is on the board, you must move it.\n"
           << "Otherwise, choose the nearest lower or higher remaining number.\n"
           << "Enter the piece number, then enter: x1 y1 x2 y2.\n"
           << "x is the column from left to right; y is the row from top to bottom.\n"
           << "Both range from 1 to 5. Example: 2 1 3 2 moves (2,1) to (3,2).\n"
           << "Red moves one square right, down, or diagonally down-right.\n"
           << "Blue moves one square left, up, or diagonally up-left.\n"
           << "A move captures any piece on the destination square, including your own.\n"
           << "Win by reaching the opposite corner or capturing the last enemy piece.\n"
           << "At either prompt, type menu to pause or quit to exit.\n"
           << "At setup, type random to shuffle your six pieces.\n"
           << "Choose Continue game to resume with the same roll and selected piece.\n";
}

PlayExit playSession(std::istream& input,
                     std::ostream& output,
                     Session& session,
                     const std::function<int()>& nextRoll,
                     const std::filesystem::path& savePath) {
    if (!session.game) {
        output << "No game in progress.\n";
        return PlayExit::BackToMenu;
    }

    const GameState& game = *session.game;
    renderBoard(output, game.board);
    if (game.phase == Phase::Finished) {
        if (game.winner) {
            output << (*game.winner == Color::Red ? "Red" : "Blue") << " wins!\n";
        }
        return PlayExit::BackToMenu;
    }

    showTurn(output, session);
    if (game.turn != session.human) {
        output << "Computer move is not available yet. Returning to menu.\n";
        return PlayExit::BackToMenu;
    }
    const auto dice = rollIfNeeded(session, nextRoll);
    if (!dice) {
        output << "No active roll for this turn.\n";
        return PlayExit::BackToMenu;
    }

    const auto candidates = getSelectablePieces(game.board, game.turn, *dice);
    if (candidates.empty()) {
        output << "No selectable piece in an active game.\n";
        return PlayExit::BackToMenu;
    }

    output << "Dice: " << *dice << "\nAvailable:";
    for (int number : candidates) output << ' ' << number;
    output << '\n';

    if (!session.selectedPiece) {
        const auto choice = promptPieceNumber(input, output, candidates, 
            [&] { saveAndReport(output, savePath, session); }
        );
        if (const auto* exit = std::get_if<PlayExit>(&choice)) {
            return *exit;
        }
        session.selectedPiece = std::get<int>(choice);
    }

    const int selected = *session.selectedPiece;
    const char prefix = (game.turn == Color::Red ? 'R' : 'B');
    output << "Selected piece: " << prefix << selected << '\n';

    std::string line;
    while (true) {
        output << "Enter x1 y1 x2 y2 (menu / save / quit): ";
        if (!std::getline(input, line)) return PlayExit::QuitProgram;
        if (line == "menu") return PlayExit::BackToMenu;
        if (line == "quit") return PlayExit::QuitProgram;
        if (line == "save") {
            saveAndReport(output, savePath, session);
            continue;
        }

        const auto parsed = parseMove(line);
        if (const auto* error = std::get_if<std::string>(&parsed)) {
            output << *error << '\n';
            continue;
        }

        const Move move = std::get<Move>(parsed);
        const auto& origin = game.board[move.from.y][move.from.x];
        if (origin && origin->color == session.human && origin->number != selected) {
            output << "Choose the starting square of " << prefix << selected << ".\n";
            continue;
        }

        const auto result = submitHumanMove(session, move);
        if (const auto* error = std::get_if<std::string>(&result)) {
            output << *error << '\n';
            continue;
        }

        const auto& applied = std::get<AppliedMove>(result);
        if (applied.captured) {
            const Piece piece = *applied.captured;
            output << "Captured " << (piece.color == Color::Red ? 'R' : 'B')
                   << piece.number << '\n';
        }

        renderBoard(output, session.game->board);
        if (session.game->winner) {
            output << (*session.game->winner == Color::Red ? "Red" : "Blue")
                   << " wins!\n";
        } else {
            showTurn(output, session);
            output << "Computer move is not available yet. Returning to menu.\n";
        }
        return PlayExit::BackToMenu;
    }
}

int runConsole(std::istream& input, std::ostream& output, Session& session, 
               const std::function<int()>& nextRoll,
               const std::filesystem::path& savePath,
               const std::function<Layout()>& nextLayout) {
    while (const auto action = promptMainMenu(input, output)) {
        switch (*action) {
            case MenuAction::NewGame: {
                const auto human = promptHumanColor(input, output);
                if (!human) return 0;

                const auto choice = promptLayout(input, output, *human, nextLayout);
                if (const auto* exit = std::get_if<PlayExit>(&choice)) {
                    if (*exit == PlayExit::QuitProgram) return 0;
                    continue;
                }

                const Layout& humanLayout = std::get<Layout>(choice);
                const Layout& redLayout  = (*human == Color::Red)  ? humanLayout : orderedLayout;
                const Layout& blueLayout = (*human == Color::Blue) ? humanLayout : orderedLayout;

                if (!startNewGame(session, *human, redLayout, blueLayout)) {
                    output << "Cannot start new game: the layout is invalid.\n";
                    continue;
                }

                output << "\nNew game. Computer layout: 1 2 3 4 5 6.\n";
                if (session.human == Color::Red) {
                    output << "You: Red (R)    AI: Blue (B)\n";
                } else {
                    output << "You: Blue (B)    AI: Red (R)\n";
                }
                break;
            }
            case MenuAction::ContinueGame: {
                if (!session.game) {
                    output << "No game in progress.\n";
                    continue;
                }
                break;
            }
            case MenuAction::SaveGame: {
                if (!session.game || session.game->phase == Phase::Finished) {
                    output << "No game in progress.\n";
                } else {
                    saveAndReport(output, savePath, session);
                }
                continue;
            }
            case MenuAction::LoadGame: {
                auto result = loadSession(savePath);
                if (const auto* error = std::get_if<std::string>(&result)) {
                    output << "Load failed: " << *error << '\n';
                    continue;
                }
                session = std::get<Session>(result);
                output << "Game loaded from " << savePath << '\n';
                break;
            }
            case MenuAction::Help:
                printHelp(output);
                continue;
            case MenuAction::Quit:
                return 0;
        }
        if (playSession(input, output, session, nextRoll, savePath) == PlayExit::QuitProgram) {
            return 0;
        }
    }
    return 0;
}

}  // namespace einstein
