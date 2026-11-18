#include "einstein/storage.h"

#include <sstream>

int main() {
    std::istringstream current("EINSTEIN 1 course_v1\nBOARD\n");
    std::string next;
    if (!einstein::readSaveHeader(current) || !std::getline(current, next) || next != "BOARD") {
        return 1;
    }
    for (const char* header : {"", "EINSTEIN 2 course_v1", "EINSTEIN 1", "EINSTEIN 1 old",
                               "EINSTEIN 1 course_v1 extra", "EINSTEIN\n1 course_v1"}) {
        std::istringstream input(header);
        if (einstein::readSaveHeader(input)) {
            return 1;
        }
    }
    return 0;
}
