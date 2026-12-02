#include "einstein/storage.h"
#include "einstein/game_controller.h"
#include "einstein/rules.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <variant>

namespace {
using namespace einstein;

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

struct TempDirectory {
    std::filesystem::path path;
    TempDirectory() {
        const auto base = std::filesystem::temp_directory_path();
        for (unsigned i = 0; ; ++i) {
            path = base / ("einstein-storage-tests-" + std::to_string(i));
            if (std::filesystem::create_directory(path)) break;
        }
    }
    ~TempDirectory() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
};

std::string readText(const std::filesystem::path& path) {
    std::ifstream input(path);
    require(static_cast<bool>(input), "Expected saved file to open");
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

void writeText(const std::filesystem::path& path, const std::string& content) {
    std::ofstream output(path);
    require(static_cast<bool>(output), "Expected test file to open for writing");
    output << content;
    output.close();
    require(static_cast<bool>(output), "Expected test file write to succeed");
}

void testHeaderValidation() {
    std::istringstream current("EINSTEIN 1 course_v1\nBOARD\n");
    std::string next;
    require(readSaveHeader(current) && std::getline(current, next) && next == "BOARD",
            "Valid header should be accepted without consuming the next line");

    for (const char* header : {"", "EINSTEIN 2 course_v1", "EINSTEIN 1", "EINSTEIN 1 old",
                               "EINSTEIN 1 course_v1 extra", "EINSTEIN\n1 course_v1"}) {
        std::istringstream input(header);
        require(!readSaveHeader(input), std::string("Invalid header accepted: ") + header);
    }
}

void testDifficultyRoundTripAndErrors() {
    TempDirectory temp;
    const auto savePath = temp.path / "save.txt";

    for (Difficulty level : {Difficulty::Easy, Difficulty::Normal, Difficulty::Hard}) {
        Session session;
        require(startNewGame(session, Color::Blue, orderedLayout, orderedLayout, level),
                "Failed to start game for save test");
        require(rollIfNeeded(session, [] { return 3; }) == 3, "Expected roll 3");

        const auto saveError = saveSession(savePath, session);
        require(!saveError, "Expected saveSession to succeed");

        const std::string savedText = readText(savePath);
        require(savedText.find("HUMAN BLUE\n") != std::string::npos,
                "Save file should keep uppercase color tokens");
        require(savedText.find("DIFFICULTY " + std::string(difficultyName(level)) + "\n") != std::string::npos,
                "Save file should contain DIFFICULTY line");

        const auto loaded = loadSession(savePath);
        const auto* restored = std::get_if<Session>(&loaded);
        require(restored && restored->game, "Expected loadSession to succeed");
        require(restored->difficulty == level && restored->human == Color::Blue,
                "Restored difficulty or human color mismatch");
        require(restored->game->turn == Color::Red &&
                restored->game->phase == Phase::NeedMove &&
                restored->game->dice == 3 &&
                !restored->selectedPiece,
                "Restored game state mismatch");
        require(restored->game->board[0][0] &&
                restored->game->board[0][0]->color == Color::Red &&
                restored->game->board[0][0]->number == 1 &&
                restored->game->board[4][4] &&
                restored->game->board[4][4]->color == Color::Blue &&
                restored->game->board[4][4]->number == 1,
                "Restored board mismatch");
    }

    Session invalidDifficultySession;
    require(startNewGame(invalidDifficultySession, Color::Red, orderedLayout, orderedLayout),
            "Failed to start game for invalid enum test");
    invalidDifficultySession.difficulty = static_cast<Difficulty>(99);
    require(saveSession(savePath, invalidDifficultySession).has_value(),
            "saveSession should reject invalid Difficulty enum");

    const std::string validTail =
        "TURN RED\n"
        "PHASE NeedRoll\n"
        "DICE 0\n"
        "WINNER NONE\n"
        "SELECTED 0\n"
        "BOARD\n"
        "1 2 3 0 0\n"
        "4 5 0 0 0\n"
        "6 0 0 0 -6\n"
        "0 0 0 -5 -4\n"
        "0 0 -3 -2 -1\n";

    const char* badSaves[] = {
        // Missing DIFFICULTY line
        "EINSTEIN 1 course_v1\nHUMAN RED\n",
        // Unknown difficulty value
        "EINSTEIN 1 course_v1\nHUMAN RED\nDIFFICULTY Extreme\n",
        // Case mismatch
        "EINSTEIN 1 course_v1\nHUMAN RED\nDIFFICULTY normal\n",
        // Extra trailing token
        "EINSTEIN 1 course_v1\nHUMAN RED\nDIFFICULTY Hard extra\n"
    };
    for (const char* prefix : badSaves) {
        const auto badPath = temp.path / "bad_save.txt";
        writeText(badPath, std::string(prefix) + validTail);
        const auto result = loadSession(badPath);
        require(std::holds_alternative<std::string>(result),
                std::string("Expected loadSession to reject bad save: ") + prefix);
    }
}
}  // namespace

int main() {
    try {
        testHeaderValidation();
        testDifficultyRoundTripAndErrors();
    } catch (const std::runtime_error& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
