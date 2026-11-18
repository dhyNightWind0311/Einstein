#pragma once

#include <iosfwd>

namespace einstein::botzone {

int handleRequest(std::istream& input, std::ostream& output, std::ostream& errors);

}  // namespace einstein::botzone
