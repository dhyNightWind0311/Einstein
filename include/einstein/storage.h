#pragma once

#include <iosfwd>

namespace einstein {

// The first line identifies the format and the course rules.
bool readSaveHeader(std::istream& input);

}  // namespace einstein
