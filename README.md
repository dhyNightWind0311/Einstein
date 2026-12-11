# 爱因斯坦棋开发环境

在项目根目录运行以下 Bash 命令。项目已打通完整本地人机对弈（含三档难度选择、存读档）与 Botzone 双阶段对战适配。每个模块的接口、算法设计流程与最新进度见[项目总览规划](outline.md#2-模块化架构与开发进度)。

## 课程棋规

本地对弈、AI 和规则测试共同采用 [rules.docx](rules.docx) 与 [einstein.pdf](einstein.pdf)（2026 年 11 月 18 日版，第 1.1 节）的棋规。

- 双方各将 1～6 号棋子布在 5×5 棋盘对角的六格三角区。红方从左上角先行，蓝方从右下角出发。
- 每回合掷骰一次。同号棋在场时必选，否则从比点数小的最大编号、比点数大的最小编号中任选一个现存候选。已掷骰的回合读档后沿用原点数。
- 红方向右、下或右下走一格，蓝方向左、上或左上走一格。落点有子必吃，包括己方棋子。
- 到达对方角点或吃掉对方最后一子即胜。进入对方其余五个出发格时，仍按普通移动和吃子判定。

本地输入使用 1～5 的 `(列,行)`，Botzone 使用 0～4 的 `[行,列]`。比赛协议以 PDF 第 3 节和 [judger.cpp](judger.cpp) 为参考，接入与联调流程见[开发规划第 5 节](outline.md#5-botzone-接入裁判联调与上线流程)及 [Botzone 详细规划](docs/botzone_plan.md)。

## 系统工具链

在 Ubuntu 上通过 APT 安装工具，安装一次即可在普通终端和 VS Code 的 WSL 终端中使用。

```bash
sudo apt update
sudo apt install build-essential cmake ninja-build gdb git libjsoncpp-dev
```

在终端运行 `command -v g++` 可查看编译器位置，Ubuntu 系统安装通常返回 `/usr/bin/g++`。项目要求编译器支持 C++17，CMake 版本至少为 3.20。CTest 随 CMake 安装。

## 在 VS Code（WSL）中开发

在 WSL 的项目根目录运行 `code .`，确认窗口左下角显示 **WSL** 和发行版名称，资源管理器顶层能看到 `CMakeLists.txt`。工作区已配置微软 C/C++ 扩展使用 `/usr/bin/g++`、C++17 和 Debug 编译数据库。

1. 按 **Ctrl+Shift+B** 执行默认的 **CMake: Build Debug**。它先用 Ninja 配置 `build/debug`，生成覆盖 CLI、测试、训练、Botzone 及课程裁判源码的 `compile_commands.json`，再编译项目。
2. 若出现 **Configure IntelliSense**，列表显示编译数据库时选择 `build/debug/compile_commands.json`，显示编译器时选择 **GCC/G++（/usr/bin/g++）**。工作区配置名称是 **WSL GCC Debug**。
3. 在“运行和调试”里选择 **Einstein CLI (WSL Debug)**，按 **F5** 构建并启动；要单步查看，在 `apps/cli_main.cpp` 的 `main` 内点击行号左侧设置断点。直接运行可按 **Ctrl+F5** 进入本地人机对弈主菜单。

如果构建成功后仍有红线，打开报错的 `.cpp`，按 **Ctrl+Shift+P** 执行 **C/C++: Log Diagnostics**，核对编译器和数据库路径。确认处于 WSL 窗口后可执行 **Developer: Reload Window** 重新加载配置。

## 构建与校验

```bash
cmake -S . -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug --parallel 2
ctest --test-dir build/debug --output-on-failure --no-tests=error
./build/debug/env_check
./build/debug/einstein_cli
```

程序预期输出 `C++17 ready: 6`，CTest 应显示六项核心测试通过；`./build/debug/einstein_cli` 启动交互式主菜单。训练与 Botzone 可选目标的命令见[开发规划第 6.2 节](outline.md#62-自动化测试与构建命令)。验证 Release 时使用独立构建目录。

```bash
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --parallel 2
ctest --test-dir build/release --output-on-failure --no-tests=error
./build/release/env_check
```

调试时运行 `gdb ./build/debug/env_check`，在 GDB 中输入 `start` 即可停在 `main`。

## 单独运行课程裁判

`judger.cpp` 引用 `jsoncpp/json.h`。启用 Botzone 时 CMake 会为裁判生成一个转发到系统 JsonCpp 的头文件。裁判使用单独的 `judger` 目标，输入空对局日志后应输出双方的布阵请求。

```bash
cmake -S . -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug -DEINSTEIN_BUILD_BOTZONE=ON
cmake --build build/debug --target judger
printf '%s\n' '{"log":[]}' | ./build/debug/judger
```

用课程裁判验证布阵和判罚、运行两方 Bot 自对弈或重放本地对局，见 [Botzone 联调说明](adapters/botzone/README.md#用课程裁判跑整盘)。
