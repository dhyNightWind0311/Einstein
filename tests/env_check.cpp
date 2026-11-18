#include <iostream>
#include <optional>

int main() {
    std::optional<int> dice = 6;
    std::cout << "C++17 ready: " << dice.value() << '\n';
    return 0;
}
