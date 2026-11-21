#pragma once

#include "einstein/types.h"

#include <filesystem>
#include <iosfwd>
#include <optional>
#include <string>
#include <variant>


namespace einstein {

bool readSaveHeader(std::istream& input);
std::optional<std::string> saveSession(const std::filesystem::path& path, const Session& session);
std::variant<Session, std::string> loadSession(const std::filesystem::path& path);

}  // namespace einstein
