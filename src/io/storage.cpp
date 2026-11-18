#include "einstein/storage.h"

#include <istream>
#include <sstream>
#include <string>

namespace einstein {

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

}  // namespace einstein
