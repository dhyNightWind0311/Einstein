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

std::optional<Move> unexpectedAiMove(const GameState&, Difficulty) {
    throw std::runtime_error("Unexpected AI turn");
}

AiMoveChooser fixedMove(Move move) {
    return [move](const GameState&, Difficulty) { return move; };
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

void testColorPrompt() {
    std::istringstream input("invalid\n1\n2\nmenu\nquit\n");
    std::ostringstream output;
    for (Color expected : {Color::Red, Color::Blue}) {
        const auto choice = promptHumanColor(input, output);
        const auto* color = std::get_if<Color>(&choice);
        require(color && *color == expected, "Color choice or retry");
    }
    require(output.str().find("Invalid input") != std::string::npos,
            "Invalid color input should print an error");
    for (PlayExit expected : {PlayExit::BackToMenu, PlayExit::QuitProgram, PlayExit::QuitProgram}) {
        const auto choice = promptHumanColor(input, output);
        const auto* exit = std::get_if<PlayExit>(&choice);
        require(exit && *exit == expected, "Color prompt menu, quit or EOF");
    }
}

void testDifficultyPrompt() {
    std::istringstream input("1\n2\n\ninvalid\n3\nmenu\nquit\n");
    std::ostringstream output;
    for (Difficulty expected : {Difficulty::Easy, Difficulty::Normal, Difficulty::Normal, Difficulty::Hard}) {
        const auto choice = promptDifficulty(input, output);
        const auto* level = std::get_if<Difficulty>(&choice);
        require(level && *level == expected, "Difficulty choice, default or retry");
    }
    for (PlayExit expected : {PlayExit::BackToMenu, PlayExit::QuitProgram, PlayExit::QuitProgram}) {
        const auto choice = promptDifficulty(input, output);
        const auto* exit = std::get_if<PlayExit>(&choice);
        require(exit && *exit == expected, "Difficulty prompt menu, quit or EOF");
    }
}

void testMenu() {
    Session session;
    int rolls = 0;
    const auto nextRoll = [&rolls] { ++rolls; return 2; };

    std::istringstream menuOnly("9\n5\n2\n3\n");
    std::ostringstream menuOutput;
    require(runConsole(menuOnly, menuOutput, session, nextRoll, {}, unexpectedLayout, unexpectedAiMove) == 0, "Menu EOF");
    const std::string menu = menuOutput.str();
    require(menu.find("Invalid option") != std::string::npos &&
            menu.find("How to play") != std::string::npos, "Menu retry and help");
    require(menu.find("No game in progress.") != std::string::npos, "Inactive game message");
    require(menu.find("Choose your color") == std::string::npos && !session.game && rolls == 0,
            "Menu EOF entered the new-game flow");

    std::istringstream play(
        "1\n1\n\ndefault\n"  // New game, human red, ordered layout.
        "menu\n2\n"     // Pause before selecting, then continue.
        "2\nmenu\n2\n"  // Select R2, pause before moving, then continue.
        "2 1 3 2\n"     // Move the previously selected piece.
        "menu\n5\n6\n1\n");
    std::ostringstream playOutput;
    int layoutCalls = 0;
    const auto nextLayout = [&] { ++layoutCalls; return orderedLayout; };
    require(runConsole(play, playOutput, session, nextRoll, {}, nextLayout, fixedMove({{3, 4}, {3, 3}})) == 0, "Menu quit");
    require(layoutCalls == 1, "Default setup should request only the computer layout");
    require(session.game && rolls == 3 && session.game->turn == Color::Red &&
            hasPiece(session.game->board[3][3], Color::Blue, 2) && !session.game->board[4][3] &&
            session.game->phase == Phase::NeedMove && session.game->dice == 2 && !session.selectedPiece &&
            !session.game->board[0][1] && hasPiece(session.game->board[1][2], Color::Red, 2),
            "Each new turn should roll once, and resuming a paused turn should reuse its roll");
    require(playOutput.str().find("Computer rolled 2: B2 (4,5) -> (4,4)\nCaptured B5") != std::string::npos,
            "Computer reply should report its roll, one-based coordinates and captured piece");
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
    const Layout computer{1, 2, 4, 3, 6, 5};
    const Position redSquares[] = {{0, 0}, {1, 0}, {2, 0}, {0, 1}, {1, 1}, {0, 2}};
    const Position blueSquares[] = {{4, 4}, {3, 4}, {2, 4}, {4, 3}, {3, 3}, {4, 2}};
    for (Color human : {Color::Red, Color::Blue}) {
        const bool red = human == Color::Red;
        Session session;
        int rolls = 0;
        int layoutCalls = 0;
        const auto nextLayout = [&] {
            ++layoutCalls;
            if (random && layoutCalls == 1) return custom;
            return computer;
        };
        std::string commands = red ? "1\n1\n" : "1\n2\n";
        commands += "3\n";
        commands += random ? "random\n" : "2 3 4 5 6 1\n";
        commands += "menu\n2\nquit\n";
        std::istringstream input(commands);
        std::ostringstream output;
        const auto nextRoll = [&rolls] { ++rolls; return 2; };
        const auto checkLayout = [&](const Board& board) {
            for (std::size_t i = 0; i < custom.size(); ++i) {
                require(hasPiece(board[redSquares[i].y][redSquares[i].x],
                                 Color::Red, red ? custom[i] : computer[i]), "Red layout order");
                require(hasPiece(board[blueSquares[i].y][blueSquares[i].x],
                                 Color::Blue, red ? computer[i] : custom[i]), "Blue layout order");
            }
        };
        int aiCalls = 0;
        const auto opening = [&](const GameState& game, Difficulty difficulty) {
            ++aiCalls;
            require(!red && game.turn == Color::Red && game.dice == 2 && difficulty == Difficulty::Hard,
                    "Red computer opening should receive the roll and chosen difficulty");
            checkLayout(game.board);
            return Move{{1, 0}, {2, 1}};
        };
        require(runConsole(input, output, session, nextRoll, {}, nextLayout, opening) == 0 &&
                layoutCalls == (random ? 2 : 1) &&
                session.game && session.human == human && session.difficulty == Difficulty::Hard &&
                session.game->turn == human && session.game->phase == Phase::NeedMove &&
                aiCalls == (red ? 0 : 1) && rolls == (red ? 1 : 2), "Custom layout and red first turn");
        const std::string sides = red ? "You: Red (R)    AI: Blue (B)" : "You: Blue (B)    AI: Red (R)";
        const std::string firstMove = red ? "First move: Red (You)" : "First move: Red (AI)";
        require(output.str().find("Computer layout (random): 1 2 4 3 6 5\n") != std::string::npos,
                "New-game summary should show the actual computer layout");
        require(output.str().find(sides + "\n" + firstMove + "\nDifficulty: Hard\n") != std::string::npos,
                "New-game summary should show the sides, first mover, and difficulty");
        if (red) checkLayout(session.game->board);
        else require(!session.game->board[0][1] && hasPiece(session.game->board[1][2], Color::Red, 2),
                     "Red computer must move before the blue prompt");
    }
}

void testCancelNewLayout() {
    Session session;
    int rolls = 0;
    const auto nextRoll = [&rolls] { ++rolls; return 2; };
    std::ostringstream output;
    // R2 is at (1,1). Select it, pause, then cancel during color, difficulty, and layout setup.
    std::istringstream cancel(
        "1\n1\n3\n2 1 3 4 5 6\n2\nmenu\n"
        "1\nmenu\n"
        "1\n2\nmenu\n"
        "1\n2\n1\n1 1 3 4 5 6\nmenu\n6\n");
    int layoutCalls = 0;
    const auto nextLayout = [&] { ++layoutCalls; return orderedLayout; };
    require(runConsole(cancel, output, session, nextRoll, {}, nextLayout, unexpectedAiMove) == 0 &&
            session.game && session.human == Color::Red && session.game->turn == Color::Red &&
            session.game->phase == Phase::NeedMove && session.game->dice == 2 && rolls == 1 &&
            session.difficulty == Difficulty::Hard && session.selectedPiece == 2 &&
            hasPiece(session.game->board[0][0], Color::Red, 2),
            "Cancelling a new game setup replaced the paused turn");
    require(layoutCalls == 1, "Only the completed setup should request a computer layout");
    std::istringstream resume("2\n1 1 2 2\nquit\n");
    require(runConsole(resume, output, session, nextRoll, {}, unexpectedLayout, fixedMove({{3, 4}, {3, 3}})) == 0 &&
            rolls == 3 && session.game && session.game->turn == Color::Red && !session.selectedPiece &&
            !session.game->board[0][0] && hasPiece(session.game->board[1][1], Color::Red, 2),
            "Resume should move the selected piece from the original custom layout");
}

void testSaveMenuAlias() {
    std::istringstream input("save\nquit\n");
    std::ostringstream output;
    require(promptMainMenu(input, output) == MenuAction::SaveGame, "Main menu should accept save");
}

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
};

void testPausedSelection() {
    TempDirectory temp;
    const auto savePath = temp.path / "saves" / "game.txt";
    Session session;
    require(startNewGame(session, Color::Red, orderedLayout, orderedLayout, Difficulty::Easy), "Start pause test");
    session.game->board[1][0].reset(); // Remove R4 so the candidates for 4 are R3 and R5.
    int rolls = 0;
    const auto nextRoll = [&rolls] { ++rolls; return 4; };

    std::istringstream beforePick("save\nmenu\n");
    std::ostringstream firstOutput;
    require(playSession(beforePick, firstOutput, session, nextRoll, savePath, unexpectedAiMove) == PlayExit::BackToMenu &&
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
    require(playSession(beforeMove, secondOutput, session, nextRoll, savePath, unexpectedAiMove) == PlayExit::BackToMenu &&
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
    std::istringstream resume("4\n2 2 3 3\nquit\n");
    std::ostringstream lastOutput;
    require(runConsole(resume, lastOutput, restored, nextRoll, savePath, unexpectedLayout, fixedMove({{4, 3}, {4, 2}})) == 0 && restored.game &&
            restored.difficulty == Difficulty::Easy && lastOutput.str().find("(Difficulty: Easy)") != std::string::npos &&
            hasPiece(restored.game->board[2][2], Color::Red, 5) && !restored.selectedPiece &&
            restored.game->turn == Color::Red && restored.game->dice == 4 && rolls == 3,
            "Resume should accept coordinates for R5 without another selection or roll");
}

void testFinalTurnFromSave() {
    TempDirectory temp;
    const auto path = temp.path / "endgame.txt";
    for (Color human : {Color::Red, Color::Blue}) {
        Session saved;
        saved.human = human;
        GameState game;
        game.turn = Color::Red;
        game.phase = Phase::NeedMove;
        game.dice = 2;
        game.board[3][3] = Piece{Color::Red, 2};
        game.board[4][4] = Piece{Color::Blue, 6};
        saved.game = game;
        require(!saveSession(path, saved), "Save endgame with pending roll");

        Session restored;
        const bool humanMoves = human == Color::Red;
        std::istringstream input(humanMoves ? "4\n2\n4 4 5 5\n6\n" : "4\n6\n");
        std::ostringstream output;
        const auto noRoll = []() -> int { throw std::runtime_error("Rerolled a saved or finished turn"); };
        const AiMoveChooser chooser = humanMoves ? AiMoveChooser(unexpectedAiMove) : fixedMove({{3, 3}, {4, 4}});
        require(runConsole(input, output, restored, noRoll, path, unexpectedLayout, chooser) == 0,
                "Load and finish game");
        require(restored.game && restored.game->phase == Phase::Finished && restored.game->winner == Color::Red &&
                !restored.game->dice && hasPiece(restored.game->board[4][4], Color::Red, 2),
                "Winning move must commit and end the game");
        const auto text = output.str();
        const auto capture = text.find("Captured B6");
        const auto finalBoard = text.find("y\\x", capture);
        const auto winner = text.find("Red wins!", finalBoard);
        require(capture != std::string::npos && finalBoard != std::string::npos &&
                winner != std::string::npos && text.find("Einstein Chess", winner) != std::string::npos,
                "Display capture, final board, winner and menu in order");
        if (!humanMoves) {
            require(text.find("Computer rolled 2: R2 (4,4) -> (5,5)") < capture,
                    "Computer should report the saved roll and winning move");
        }
    }
}

void testComputerCandidatesBeforeCapture() {
    Session session;
    session.human = Color::Blue;
    auto& game = session.game.emplace();
    game.turn = Color::Red;
    game.phase = Phase::NeedMove;
    game.dice = 4;
    game.board[1][1] = Piece{Color::Red, 3};
    game.board[1][2] = Piece{Color::Red, 6};
    game.board[4][4] = Piece{Color::Blue, 1};

    int rolls = 0;
    const auto nextRoll = [&] { ++rolls; return 1; };
    std::istringstream input("menu\n");
    std::ostringstream output;
    const auto exit = playSession(input, output, session, nextRoll, {}, fixedMove({{1, 1}, {2, 1}}));
    require(exit == PlayExit::BackToMenu && rolls == 1 && session.game->turn == Color::Blue &&
            session.game->dice == 1 && hasPiece(session.game->board[1][2], Color::Red, 3),
            "The computer should use its pending 4, capture R6 and roll only for the next turn");
    require(output.str().find("Available: 3 6\nComputer rolled 4: R3 (2,2) -> (3,2)\nCaptured R6") != std::string::npos,
            "Computer output should include both original candidates even after one is captured");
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
            require(playSession(input, output, session, [] { return 2; }, {}, unexpectedAiMove) == PlayExit::QuitProgram,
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
        testColorPrompt();
        testDifficultyPrompt();
        testMenu();
        testLayoutInput();
        testLayoutFromMenu(false);
        testLayoutFromMenu(true);
        testCancelNewLayout();
        testPausedSelection();
        testFinalTurnFromSave();
        testComputerCandidatesBeforeCapture();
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
