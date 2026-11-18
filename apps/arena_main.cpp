#include <iostream>
#include <string_view>

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        std::cout << "对战评估入口。待实现功能：配对对局、指标统计和 CSV 导出。\n";
        return 0;
    }
    std::cerr << "对战评估入口。待实现功能：配对对局、指标统计和 CSV 导出。\n";
    return 1;
}
