#pragma once

#include "einstein/types.h"

#include <iosfwd>
#include <vector>
#include <string>
#include <variant>

#include <functional>
#include <filesystem>


namespace einstein {

enum class MenuAction {
    NewGame, ContinueGame, SaveGame, LoadGame, Help, Quit
};
enum class PlayExit { BackToMenu, QuitProgram };

void renderBoard(std::ostream& output, const Board& board);

std::optional<Color> promptHumanColor(std::istream& input, std::ostream& output);
std::variant<Layout, PlayExit> promptLayout(std::istream& input,
                                            std::ostream& output,
                                            Color color,
                                            const std::function<Layout()>& nextLayout);
void showTurn(std::ostream& output, Session& session);

std::variant<int, PlayExit> promptPieceNumber(std::istream& input, 
                                              std::ostream& output,
                                              const std::vector<int>& candidates,
                                              const std::function<void()>& onSave);
std::variant<Move, std::string> parseMove(const std::string& line);

int runConsole(std::istream& input, 
               std::ostream& output, 
               Session& session,
               const std::function<int()>& nextRoll,
               const std::filesystem::path& savePath,
               const std::function<Layout()>& nextLayout);

std::optional<MenuAction> promptMainMenu(std::istream& input, std::ostream& output);
void printHelp(std::ostream& output);

PlayExit playSession(std::istream& input, 
                     std::ostream& output,
                     Session& session,
                     const std::function<int()>& nextRoll,
                     const std::filesystem::path& savePath);

}  // namespace einstein
