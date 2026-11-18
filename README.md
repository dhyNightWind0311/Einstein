# 爱因斯坦棋开发环境

在项目根目录运行以下 Bash 命令。当前阶段提供 C++17 环境检查程序，使用标准库的 `std::optional` 验证编译、链接和运行。

## 课程棋规

本地对弈、AI 和规则测试共同采用 [rules.docx](rules.docx) 与 [einstein.pdf](einstein.pdf)（2026 年 11 月 18 日版，第 1.1 节）的棋规。

- 双方各将 1～6 号棋子布在 5×5 棋盘对角的六格三角区。红方从左上角先行，蓝方从右下角出发。
- 每回合掷骰一次。同号棋在场时必选，否则从比点数小的最大编号、比点数大的最小编号中任选一个现存候选。已掷骰的回合读档后沿用原点数。
- 红方向右、下或右下走一格，蓝方向左、上或左上走一格。落点有子必吃，包括己方棋子。
- 到达对方角点或吃掉对方最后一子即胜。进入对方其余五个出发格时，仍按普通移动和吃子判定。

本地输入使用 1～5 的 `(列,行)`，Botzone 使用 0～4 的 `[行,列]`。比赛协议以 PDF 第 3 节和 [judger.cpp](judger.cpp) 为参考，坐标换算示例见 [开发规划第 8 节](outline.md#8-botzone-接口预留)。

## 系统工具链

在 Ubuntu 上通过 APT 安装工具，安装一次即可在普通终端和 VS Code 的 WSL 终端中使用。

```bash
sudo apt update
sudo apt install build-essential cmake ninja-build gdb git libjsoncpp-dev
```

在终端运行 `command -v g++` 可查看编译器位置，Ubuntu 系统安装通常返回 `/usr/bin/g++`。项目要求编译器支持 C++17，CMake 版本至少为 3.20。CTest 随 CMake 安装。

## 构建与校验

```bash
cmake -S . -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug --parallel 2
ctest --test-dir build/debug --output-on-failure --no-tests=error
./build/debug/env_check
```

程序预期输出 `C++17 ready: 6`，CTest 应显示 `env_check` 通过。验证 Release 时使用独立构建目录。

```bash
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --parallel 2
ctest --test-dir build/release --output-on-failure --no-tests=error
./build/release/env_check
```

调试时运行 `gdb ./build/debug/env_check`，在 GDB 中输入 `start` 即可停在 `main`。

## 单独运行课程裁判

`judger.cpp` 引用 `jsoncpp/json.h`，Ubuntu 的开发包提供 `/usr/include/jsoncpp/json/json.h`。以下命令在构建目录建立头文件路径映射，再用空对局日志触发双方布阵请求。输出的 JSON 应包含 `command="request"` 和双方各自的六格 `region`。

```bash
mkdir -p build/judger-include
ln -sfnT /usr/include/jsoncpp/json build/judger-include/jsoncpp
g++ -std=c++17 -Wall -Wextra -Wpedantic -Ibuild/judger-include judger.cpp -ljsoncpp -o build/judger
printf '%s\n' '{"log":[]}' | ./build/judger
```
