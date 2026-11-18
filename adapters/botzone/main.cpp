#include "protocol.h"

#include <iostream>

int main() {
    return einstein::botzone::handleRequest(std::cin, std::cout, std::cerr);
}
