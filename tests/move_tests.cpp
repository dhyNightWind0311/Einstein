#include "einstein/console_ui.h"
#include "einstein/game_controller.h"
#include "einstein/storage.h"

#include <filesystem>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using namespace einstein;

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

Layout unexpectedLayout() {
    throw std::runtime_error("Unexpected random layout request");
}

bool hasPiece(const std::optional<Piece>& cell, Color color, int number) {
    return cell && cell->color == color && cell->number == number;
}

void testInput() {
    const auto parsed = parseMove("  2 1\t3  5 ");
    const auto* move = std::get_if<Move>(&parsed);
    require(move && move->from.x == 1 && move->from.y == 0 &&
            move->to.x == 2 && move->to.y == 4, "Coordinate conversion");
    for (const char* line : {"", "2 1 3", "2 1 3 2 5", "2 1 3 2abc", "0 1 3 2", "2 1 6 2"}) {
        const auto result = parseMove(line);
        const auto* error = std::get_if<std::string>(&result);
        require(error && !error->empty(), std::string("Expected input error for: ") + line);
    }
    std::istringstream input("4\n6\n");
    std::ostringstream output;
    const auto noSave = [] {};
    const auto choice = promptPieceNumber(input, output, {3, 6}, noSave);
    const auto* number = std::get_if<int>(&choice);
    require(number && *number == 6, "Retry with the other eligible piece");
    const auto eof = promptPieceNumber(input, output, {3, 6}, noSave);
    const auto* exit = std::get_if<PlayExit>(&eof);
    require(exit && *exit == PlayExit::QuitProgram, "EOF while choosing a piece");
}

void testMenu() {
    Session session;
    int rolls = 0;
    const auto nextRoll = [&rolls] { ++rolls; return 2; };

    std::istringstream menuOnly("9\n5\n2\n3\n");
    std::ostringstream menuOutput;
    require(runConsole(menuOnly, menuOutput, session, nextRoll, {}, unexpectedLayout) == 0, "Menu EOF");
    const std::string menu = menuOutput.str();
    require(menu.find("Invalid option") != std::string::npos &&
            menu.find("How to play") != std::string::npos, "Menu retry and help");
    require(menu.find("No game in progress.") != std::string::npos, "Inactive game message");
    require(menu.find("Choose your color") == std::string::npos && !session.game && rolls == 0,
            "Menu EOF entered the new-game flow");

    std::istringstream play(
        "1\n1\ndefault\n"  // New game, human red, ordered layout.
        "menu\n2\n"     // Pause before selecting, then continue.
        "2\nmenu\n2\n"  // Select R2, pause before moving, then continue.
        "2 1 3 2\n"     // Move the previously selected piece.
        "5\n6\n1\n");
    std::ostringstream playOutput;
    require(runConsole(play, playOutput, session, nextRoll, {}, unexpectedLayout) == 0, "Menu quit");
    require(session.game && rolls == 1 && session.game->turn == Color::Blue &&
            session.game->phase == Phase::NeedRoll && !session.game->dice && !session.selectedPiece &&
            !session.game->board[0][1] && hasPiece(session.game->board[1][2], Color::Red, 2),
            "Two pauses and one move should consume exactly one roll");
    require(playOutput.str().find("How to play") != std::string::npos && play.peek() == '1',
            "Return to menu after move, then quit before next command");
}

void testLayoutInput() {
    const Layout custom{2, 3, 4, 5, 6, 1};
    for (const char* invalid : {"", "1 2 3 4 5", "1 2 3 4 5 6 7", "1 2 3 4 5 5",
                                "0 2 3 4 5 6", "1 2 7 4 5 6", "1 2 3 4 5x 6", "123456"}) {
        std::istringstream input(std::string(invalid) + "\n  2 3\t4 5 6 1  \n");
        std::ostringstream output;
        const auto result = promptLayout(input, output, Color::Red, unexpectedLayout);
        const auto* layout = std::get_if<Layout>(&result);
        require(layout && *layout == custom && output.str().find("Invalid layout") != std::string::npos,
                std::string("Expected layout retry for: ") + invalid);
    }

    std::istringstream input("default\nmenu\nquit\n");
    std::ostringstream output;
    require(std::get<Layout>(promptLayout(input, output, Color::Blue, unexpectedLayout)) == orderedLayout, "Default layout");
    for (PlayExit expected : {PlayExit::BackToMenu, PlayExit::QuitProgram, PlayExit::QuitProgram}) {
        const auto result = promptLayout(input, output, Color::Blue, unexpectedLayout);
        const auto* exit = std::get_if<PlayExit>(&result);
        require(exit && *exit == expected, "Layout menu, quit or EOF");
    }
}

void testLayoutFromMenu(bool random) {
    const Layout custom{2, 3, 4, 5, 6, 1};
    const Position redSquares[] = {{0, 0}, {1, 0}, {2, 0}, {0, 1}, {1, 1}, {0, 2}};
    const Position blueSquares[] = {{4, 4}, {3, 4}, {2, 4}, {4, 3}, {3, 3}, {4, 2}};
    for (Color human : {Color::Red, Color::Blue}) {
        const bool red = human == Color::Red;
        Session session;
        int rolls = 0;
        int layoutCalls = 0;
        const auto nextLayout = [&] {
            ++layoutCalls;
            return custom;
        };
        std::string commands = red ? "1\n1\n" : "1\n2\n";
        commands += random ? "random\n" : "2 3 4 5 6 1\n";
        commands += red ? "menu\n2\nquit\n" : "2\nquit\n";
        std::istringstream input(commands);
        std::ostringstream output;
        const auto nextRoll = [&rolls] { ++rolls; return 2; };
        require(runConsole(input, output, session, nextRoll, {}, nextLayout) == 0 &&
                layoutCalls == (random ? 1 : 0) &&
                session.game && session.human == human && session.game->turn == Color::Red &&
                rolls == (red ? 1 : 0), "Custom layout and red first turn");
        for (std::size_t i = 0; i < custom.size(); ++i) {
            const auto& board = session.game->board;
            require(hasPiece(board[redSquares[i].y][redSquares[i].x],
                             Color::Red, red ? custom[i] : orderedLayout[i]), "Red layout order");
            require(hasPiece(board[blueSquares[i].y][blueSquares[i].x],
                             Color::Blue, red ? orderedLayout[i] : custom[i]), "Blue layout order");
        }
    }
}

void testCancelNewLayout() {
    Session session;
    int rolls = 0;
    const auto nextRoll = [&rolls] { ++rolls; return 2; };
    std::ostringstream output;
    // R2 is at (1,1). Select it, pause, then abandon a new blue layout.
    std::istringstream cancel("1\n1\n2 1 3 4 5 6\n2\nmenu\n1\n2\n1 1 3 4 5 6\nmenu\n6\n");
    require(runConsole(cancel, output, session, nextRoll, {}, unexpectedLayout) == 0 &&
            session.game && session.human == Color::Red && session.game->turn == Color::Red &&
            session.game->phase == Phase::NeedMove && session.game->dice == 2 && rolls == 1 &&
            session.selectedPiece == 2 && hasPiece(session.game->board[0][0], Color::Red, 2),
            "Cancelling a new layout replaced the paused turn");
    std::istringstream resume("2\n1 1 2 2\n6\n");
    require(runConsole(resume, output, session, nextRoll, {}, unexpectedLayout) == 0 && rolls == 1 &&
            session.game && session.game->turn == Color::Blue && !session.selectedPiece &&
            !session.game->board[0][0] && hasPiece(session.game->board[1][1], Color::Red, 2),
            "Resume should move the selected piece from the original custom layout");
}

void testSaveMenuAlias() {
    std::istringstream input("save\nquit\n");
    std::ostringstream output;
    require(promptMainMenu(input, output) == MenuAction::SaveGame, "Main menu should accept save");
}

void testPausedSelection() {
    struct TempDirectory {
        std::filesystem::path path;
        TempDirectory() {
            const auto base = std::filesystem::temp_directory_path();
            for (unsigned i = 0; ; ++i) {
                path = base / ("einstein-move-tests-" + std::to_string(i));
                if (std::filesystem::create_directory(path)) break;
            }
        }
        ~TempDirectory() {
            std::error_code ignored;
            std::filesystem::remove_all(path, ignored);
        }
    } temp;
    const auto savePath = temp.path / "saves" / "game.txt";
    Session session;
    require(startNewGame(session, Color::Red, orderedLayout, orderedLayout), "Start pause test");
    session.game->board[1][0].reset(); // Remove R4 so the candidates for 4 are R3 and R5.
    int rolls = 0;
    const auto nextRoll = [&rolls] { ++rolls; return 4; };

    std::istringstream beforePick("save\nmenu\n");
    std::ostringstream firstOutput;
    require(playSession(beforePick, firstOutput, session, nextRoll, savePath) == PlayExit::BackToMenu &&
            !session.selectedPiece && session.game->phase == Phase::NeedMove &&
            session.game->turn == Color::Red && session.game->dice == 4 && rolls == 1,
            "Pausing before selection lost the turn");
    const auto firstSave = loadSession(savePath);
    const auto* first = std::get_if<Session>(&firstSave);
    require(first && first->game && first->game->phase == Phase::NeedMove &&
            first->game->dice == 4 && !first->selectedPiece,
            "Save command at piece selection");

    // Try moving the other eligible piece, then try moving R5 backwards.
    std::istringstream beforeMove("5\nsave\n3 1 4 1\n2 2 1 2\nmenu\n");
    std::ostringstream secondOutput;
    require(playSession(beforeMove, secondOutput, session, nextRoll, savePath) == PlayExit::BackToMenu &&
            session.selectedPiece == 5 && session.game->turn == Color::Red &&
            session.game->phase == Phase::NeedMove && session.game->dice == 4 && rolls == 1 &&
            hasPiece(session.game->board[0][2], Color::Red, 3) &&
            hasPiece(session.game->board[1][1], Color::Red, 5),
            "Save, invalid moves or pause changed the selection");
    const auto secondSave = loadSession(savePath);
    const auto* second = std::get_if<Session>(&secondSave);
    require(second && second->game && second->game->phase == Phase::NeedMove &&
            second->game->dice == 4 && second->selectedPiece == 5,
            "Save command at coordinate entry");

    Session restored;
    std::istringstream resume("4\n2 2 3 3\n6\n");
    std::ostringstream lastOutput;
    require(runConsole(resume, lastOutput, restored, nextRoll, savePath, unexpectedLayout) == 0 && restored.game &&
            hasPiece(restored.game->board[2][2], Color::Red, 5) && !restored.selectedPiece &&
            restored.game->turn == Color::Blue && !restored.game->dice && rolls == 1,
            "Resume should accept coordinates for R5 without another selection or roll");
}

void testQuitDuringTurn() {
    for (bool selected : {false, true}) {
        for (bool eof : {false, true}) {
            Session session;
            require(startNewGame(session, Color::Red, orderedLayout, orderedLayout), "Start quit test");
            std::string commands = selected ? "2\n" : "";
            if (!eof) commands += "quit\n6\n";
            std::istringstream input(commands);
            std::ostringstream output;
            require(playSession(input, output, session, [] { return 2; }, {}) == PlayExit::QuitProgram,
                    "Quit or EOF during a turn should exit the program");
            require(session.game->phase == Phase::NeedMove && session.game->dice == 2 &&
                    session.selectedPiece == (selected ? std::optional<int>{2} : std::nullopt),
                    "Exiting during input should not commit a move");
            if (!eof) require(input.peek() == '6', "Read past quit command");
        }
    }
}

void testValidation() {
    GameState game;
    game.phase = Phase::NeedMove;
    game.dice = 4;
    // Missing 4: only 3 and 6 may move.
    for (Color color : {Color::Red, Color::Blue}) {
        game.turn = color;
        game.board[2][2] = Piece{color, 3};
        game.board[2][1] = Piece{color, 6};
        game.board[1][1] = Piece{color, 1};
        game.board[3][1] = Piece{color == Color::Red ? Color::Blue : Color::Red, 4};
        const int step = color == Color::Red ? 1 : -1;
        for (int y = 0; y < boardSize; ++y) {
            for (int x = 0; x < boardSize; ++x) {
                const bool expected = (x == 2 + step && y == 2) ||
                                      (x == 2 && y == 2 + step) ||
                                      (x == 2 + step && y == 2 + step);
                require(!validateMove(game, {{2, 2}, {x, y}}) == expected, "Direction or distance");
            }
        }
        require(!validateMove(game, {{1, 2}, {1, 2 + step}}), "Upper candidate");
        for (Move invalid : {Move{{1, 1}, {1, 1 + step}}, Move{{1, 3}, {1, 3 + step}},
                             Move{{0, 0}, {1, 1}}, Move{{-1, 2}, {0, 2}}, Move{{2, 2}, {5, 2}}}) {
            require(validateMove(game, invalid).has_value(), "Ineligible piece, origin or destination");
        }
    }
}

void testCapturesAndWins() {
    struct Case {
        const char* name;
        Color mover;
        Position from;
        Position to;
        std::optional<Piece> target;
        bool anotherOpponent;
        bool wins;
    };
    const Case cases[] = {
        {"Empty landing in enemy region", Color::Red, {2, 3}, {3, 3}, {}, true, false},
        {"Own capture", Color::Red, {1, 0}, {1, 1}, Piece{Color::Red, 5}, true, false},
        {"Opponent capture", Color::Blue, {2, 3}, {1, 2}, Piece{Color::Red, 3}, true, false},
        {"Last enemy", Color::Red, {1, 2}, {2, 2}, Piece{Color::Blue, 4}, false, true},
        {"Red goal", Color::Red, {3, 3}, {4, 4}, {}, true, true},
        {"Blue goal", Color::Blue, {1, 1}, {0, 0}, {}, true, true},
    };
    for (const auto& c : cases) {
        const Color opponent = c.mover == Color::Red ? Color::Blue : Color::Red;
        GameState game;
        game.turn = c.mover;
        game.phase = Phase::NeedMove;
        game.dice = 2;
        game.board[c.from.y][c.from.x] = Piece{c.mover, 2};
        game.board[c.to.y][c.to.x] = c.target;
        if (c.anotherOpponent) game.board[4][0] = Piece{opponent, 6};

        const auto result = applyMove(game, {c.from, c.to});
        const auto* applied = std::get_if<AppliedMove>(&result);
        require(applied != nullptr, c.name);
        const auto& next = applied->next;
        require(!next.board[c.from.y][c.from.x] && hasPiece(next.board[c.to.y][c.to.x], c.mover, 2), c.name);
        require(applied->captured.has_value() == c.target.has_value(), c.name);
        if (c.target) require(hasPiece(applied->captured, c.target->color, c.target->number), c.name);
        require(!next.dice && next.turn == (c.wins ? c.mover : opponent), c.name);
        require(next.phase == (c.wins ? Phase::Finished : Phase::NeedRoll), c.name);
        require(next.winner == (c.wins ? std::optional<Color>{c.mover} : std::nullopt), c.name);
        require(hasPiece(game.board[c.from.y][c.from.x], c.mover, 2) && game.dice == 2, c.name);
        if (c.wins) {
            require(std::holds_alternative<std::string>(applyMove(next, {c.from, c.to})), c.name);
        }
    }
}

void testHumanTurn() {
    Session session;
    const Move legal{{1, 0}, {2, 1}};
    require(std::holds_alternative<std::string>(submitHumanMove(session, legal)), "No session");
    require(startNewGame(session, Color::Red, orderedLayout, orderedLayout), "Start red");
    require(std::holds_alternative<std::string>(submitHumanMove(session, legal)), "Move before roll");
    int rolls = 0;
    const auto fixed = [&rolls] { ++rolls; return 2; };
    require(rollIfNeeded(session, fixed) == 2, "First roll");
    const auto invalid = submitHumanMove(session, {{1, 0}, {0, 0}});
    require(std::holds_alternative<std::string>(invalid), "Illegal human move");
    require(session.game->phase == Phase::NeedMove && session.game->turn == Color::Red &&
            session.game->dice == 2 && !session.game->winner &&
            hasPiece(session.game->board[0][0], Color::Red, 1) &&
            hasPiece(session.game->board[0][1], Color::Red, 2), "Rejected move changed game");
    require(rollIfNeeded(session, fixed) == 2 && rolls == 1, "Rerolled on retry");
    require(std::holds_alternative<AppliedMove>(submitHumanMove(session, legal)), "Retry legal move");
    require(!session.game->board[0][1] && hasPiece(session.game->board[1][2], Color::Red, 2) &&
            session.game->turn == Color::Blue && session.game->phase == Phase::NeedRoll &&
            !session.game->dice, "Controller did not commit move");
    require(rollIfNeeded(session, fixed) == 2, "Blue roll");
    const Move blueMove{{3, 4}, {2, 3}};
    require(std::holds_alternative<std::string>(submitHumanMove(session, blueMove)), "Moved for AI");
    session.human = Color::Blue;
    require(std::holds_alternative<AppliedMove>(submitHumanMove(session, blueMove)), "Blue human move");
}
}  // namespace

int main() {
    try {
        testInput();
        testMenu();
        testLayoutInput();
        testLayoutFromMenu(false);
        testLayoutFromMenu(true);
        testCancelNewLayout();
        testPausedSelection();
        testQuitDuringTurn();
        testValidation();
        testCapturesAndWins();
        testHumanTurn();
        testSaveMenuAlias();
    } catch (const std::runtime_error& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
