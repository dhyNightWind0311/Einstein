#include "einstein/storage.h"
#include "einstein/rules.h"

#include <istream>
#include <sstream>
#include <string>
#include <string_view>
#include <fstream>

#include <algorithm>
#include <charconv>


namespace einstein {

namespace {

std::optional<Difficulty> parseDifficulty(const std::string& text) {
    if (text == "Easy") return Difficulty::Easy;
    if (text == "Normal") return Difficulty::Normal;
    if (text == "Hard") return Difficulty::Hard;
    return std::nullopt;
}

std::optional<std::string> validateSession(const Session& session) {
    if (!session.game) {
        return "No game to save.";
    }
    if (difficultyName(session.difficulty).empty()) {
        return "Invalid DIFFICULTY value.";
    }
    const GameState& game = *session.game;
    std::array<bool, 7> redSeen{};
    std::array<bool, 7> blueSeen{};

    for (const auto& row : game.board) {
        for (const auto& cell : row) {
            if (!cell) continue;
            const int number = cell->number;
            if (number < 1 || number > 6) {
                return "Piece number must be between 1 and 6.";
            }
            auto& seen = (cell->color == Color::Red ? redSeen : blueSeen);
            if (seen[number]) return "Duplicate piece number.";
            seen[number] = true;
        }
    }

    const bool redWon = checkWinner(game.board, Color::Red).has_value();
    const bool blueWon = checkWinner(game.board, Color::Blue).has_value();
    if (game.phase == Phase::Finished) {
        if (redWon == blueWon) return "Finished board must have exactly one winner.";

        const Color boardWinner = (redWon ? Color::Red : Color::Blue);
        if (game.winner != boardWinner || game.turn != boardWinner) {
            return "Winner or turn does not match the finished board.";
        }
        if (game.dice || session.selectedPiece) {
            return "Finished game cannot have a pending roll or selection.";
        }
        return std::nullopt;
    }
    if (game.winner || redWon || blueWon) {
        return "Active game already has a winner.";
    }
    if (game.phase == Phase::NeedRoll) {
        if (game.dice || session.selectedPiece) {
            return "NeedRoll cannot have a roll or a selected piece.";
        }
        return std::nullopt;
    }
    if (game.phase != Phase::NeedMove) {
        return "Unknown game phase.";
    }
    if (!game.dice || *game.dice < 1 || *game.dice > 6) {
        return "NeedMove requires a roll from 1 to 6.";
    }
    if (session.selectedPiece) {
        if (game.turn != session.human) {
            return "A human piece is selected on the computer's turn.";
        }
        const auto candidates = getSelectablePieces(game.board, game.turn, *game.dice);
        if (std::find(candidates.begin(), candidates.end(), *session.selectedPiece) == candidates.end()) {
            return "Selected piece cannot move with the saved roll.";
        }
    }
    return std::nullopt;
}

std::string_view saveColorName(Color color) {
    switch (color) {
        case Color::Red:  return "RED";
        case Color::Blue: return "BLUE";
    }
    return {};
}

void writeSession(std::ostream& output, const Session& session) {
    const GameState& game = *session.game;

    output << "EINSTEIN 1 course_v1\n";
    output << "HUMAN " << saveColorName(session.human) << '\n';
    output << "DIFFICULTY " << difficultyName(session.difficulty) << '\n';
    output << "TURN " << saveColorName(game.turn) << '\n';

    switch (game.phase) {
        case Phase::NeedRoll: output << "PHASE NeedRoll\n"; break;
        case Phase::NeedMove: output << "PHASE NeedMove\n"; break;
        case Phase::Finished: output << "PHASE Finished\n"; break;
    }

    output << "DICE " << game.dice.value_or(0) << '\n';
    output << "WINNER " << (game.winner ? saveColorName(*game.winner) : "NONE") << '\n';
    output << "SELECTED " << session.selectedPiece.value_or(0) << '\n';
    output << "BOARD\n";

    for (const auto& row : game.board) {
        for (int x = 0; x < boardSize; ++x) {
            if (x > 0) output << ' ';
            const auto& cell = row[x];
            int code = 0;
            if (cell) {
                code = (cell->color == Color::Red ? cell->number : -cell->number);
            }
            output << code;
        }
        output << '\n';
    }
}

bool readField(std::istream& input, const std::string& expected, std::string& value) {
    std::string line;
    if (!std::getline(input, line)) return false;

    std::istringstream fields(line);
    std::string key, extra;
    return (fields >> key >> value) && key == expected && !(fields >> extra);
}

bool parseInt(const std::string& text, int& value) {
    const char* first = text.data();
    const char* last = first + text.size();
    const auto [end, ec] = std::from_chars(first, last, value);
    return ec == std::errc{} && last == end;
}

std::optional<Color> parseColor(const std::string& text) {
    if (text == "RED") return Color::Red;
    if (text == "BLUE") return Color::Blue;
    return std::nullopt;
}

}  // namespace


bool readSaveHeader(std::istream& input) {
    std::string line;
    if (!std::getline(input, line)) {
        return false;
    }
    std::istringstream fields(line);
    std::string magic, version, rules, extra;
    return (fields >> magic >> version >> rules) && magic == "EINSTEIN" &&
            version == "1" && rules == "course_v1" && !(fields >> extra);
}

std::optional<std::string> saveSession(const std::filesystem::path& path, const Session& session) {
    if (auto error = validateSession(session)) {
        return error;
    }
    const auto filename = path.filename();
    if (filename.empty() || filename == "." || filename == "..") {
        return "Save path must include a file name.";
    }

    const auto parent = path.parent_path();
    if (!parent.empty()) {
        std::error_code ec;
        std::filesystem::create_directories(parent, ec);
        if (ec) {
            return "Cannot create save directory " + parent.string() + ": " + ec.message();
        }
    }

    std::filesystem::path tempDir;
    for (std::size_t index = 0; ; ++index) {
        tempDir = parent / (filename.string() + ".tmp." + std::to_string(index));
        std::error_code ec;
        if (std::filesystem::create_directory(tempDir, ec)) {
            break;
        }
        if (ec && ec != std::errc::file_exists) {
            return "Cannot create temporary save directory " + tempDir.string() + ": " + ec.message();
        }
    }
    const std::filesystem::path tempFile = tempDir / "data";
    const auto cleanup = [&] {
        std::error_code ignored;
        std::filesystem::remove(tempFile, ignored);
        std::filesystem::remove(tempDir, ignored);
    };

    std::ofstream output(tempFile);
    if (!output) {
        cleanup();
        return "Cannot open temporary save file: " + tempFile.string();
    }

    writeSession(output, session);
    output.close();
    if (!output) {
        cleanup();
        return std::string{"Failed to write the complete save file."};
    }

    std::error_code renameError;
    std::filesystem::rename(tempFile, path, renameError);
    if (renameError) {
        cleanup();
        return "Cannot replace save file: " + renameError.message();
    }

    cleanup();
    return std::nullopt;
}

std::variant<Session, std::string> loadSession(const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input) {
        return "Cannot open save file: " + path.string();
    }
    if (!readSaveHeader(input)) {
        return "Invalid save header or version.";
    }
    Session loaded;
    loaded.game.emplace();
    GameState& game = *loaded.game;

    // load human field.
    std::string value;
    if (!readField(input, "HUMAN", value)) {
        return "Expected HUMAN field.";
    }
    const auto human = parseColor(value);
    if (!human) return "Invalid HUMAN color.";
    loaded.human = *human;

    // load difficulty field.
    if (!readField(input, "DIFFICULTY", value)) {
        return "Expected DIFFICULTY field.";
    }
    const auto difficulty = parseDifficulty(value);
    if (!difficulty) {
        return "Invalid DIFFICULTY value.";
    }
    loaded.difficulty = *difficulty;

    // load turn field.
    if (!readField(input, "TURN", value)) {
        return "Expected TURN field.";
    }
    const auto turn = parseColor(value);
    if (!turn) return "Invalid TURN color.";
    game.turn = *turn;

    // load game phase field.
    if (!readField(input, "PHASE", value)) {
        return "Expected PHASE field.";
    }
    if (value == "NeedRoll") {
        game.phase = Phase::NeedRoll;
    } else if (value == "NeedMove") {
        game.phase = Phase::NeedMove;
    } else if (value == "Finished") {
        game.phase = Phase::Finished;
    } else {
        return "Invalid PHASE value.";
    }

    // load dice.
    int dice = 0;
    if (!readField(input, "DICE", value) || !parseInt(value, dice) || dice < 0 || dice > 6) {
        return "Invalid DICE field.";
    }
    if (dice != 0) game.dice = dice;

    if (!readField(input, "WINNER", value)) {
        return "Expected WINNER field.";
    }
    if (value != "NONE") {
        const auto winner = parseColor(value);
        if (!winner) return "Invalid WINNER color.";
        game.winner = *winner;
    }

    // load selected piece.
    int selected = 0;
    if (!readField(input, "SELECTED", value) || !parseInt(value, selected) ||
        selected < 0 || selected > 6) {
        return "Invalid SELECTED field.";
    }
    if (selected != 0) loaded.selectedPiece = selected;

    // load board.
    std::string line;
    if (!std::getline(input, line)) {
        return std::string{"Missing BOARD marker."};
    }

    std::istringstream marker(line);
    std::string word, extra;
    if (!(marker >> word) || word != "BOARD" || (marker >> extra)) {
        return std::string{"Expected BOARD marker."};
    }

    for (int y = 0; y < boardSize; ++y) {
        if (!std::getline(input, line)) return std::string{"Board is truncated."};
        std::istringstream row(line);

        for (int x = 0; x < boardSize; ++x) {
            std::string token;
            int code = 0;
            if (!(row >> token) || !parseInt(token, code) || code < -6 || code > 6) {
                return "Invalid board cell at (" + std::to_string(x + 1) + "," + std::to_string(y + 1) + ").";
            }

            if (code > 0) game.board[y][x] = Piece{Color::Red, code};
            if (code < 0) game.board[y][x] = Piece{Color::Blue, -code};
        }
        if (row >> extra) return std::string{"Too many cells in board row."};
    }

    if (input >> extra) return std::string{"Unexpected data after board."};
    if (input.bad()) return std::string{"Error reading save file."};

    if (auto error = validateSession(loaded)) return *error;
    return loaded;
}

}  // namespace einstein
