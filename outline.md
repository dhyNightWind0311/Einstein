# 爱因斯坦棋 Linux 开发与实现规划

本文用于指导 C++ 课程大作业的后续实现，覆盖 Linux 开发环境、CMake 构建、目录组织、棋规与对局流程、存档、AI 搜索与训练、测试和 Botzone 接口预留。

**课程棋规共同依据 [rules.docx](rules.docx) 和 [einstein.pdf](einstein.pdf)（2026 年 11 月 18 日版，第 1.1 节）。** 本地对弈、AI、训练和规则测试共用下述棋规。Botzone 的坐标、消息和裁决另见 PDF 第 3 节及 [judger.cpp](judger.cpp)。本文中的架构、工具版本、训练规模、评分权重和阶段安排均为实施建议，不是课程新增要求。

本地 CLI 已支持从新局到终局的连续人机对弈，可选择难度、暂停、保存并读档继续。Easy 已使用单步 Greedy，Normal 和 Hard 暂用 RandomLegal。各模块进度见第 3.4 节，阶段状态见第 9 节。

## 1. 产品范围与固定棋规

### 1.1 第一版产品

完成一款终端中的单盘人机对弈程序，使用 C++17，实现新局（含三档难度选择）、继续、保存、读取、操作说明和退出。清楚显示棋盘、坐标、人员方与 AI 方阵营、当前难度、先手、当前行动方、骰子点数和本回合可选棋子。

本地入口提供三档自选难度：

- **Easy（简单贪心）**：单步评估的简单 `Greedy` 策略，适合入门体验与规则基线验证；
- **Normal（浅层搜索，默认推荐）**：浅层 Expectiminimax 搜索（Depth 2），目标是与普通人类玩家保持约 55 开的可玩体验；
- **Hard（竞赛级强算法）**：融合深层迭代加深、等价骰面合并、优化评估、预算保护与优势布阵的强搜索引擎，**核心定位是在 Botzone 机器对战中精益求精**，同时也在本地开局入口作为最高难度开放给想要挑战的玩家。

第一版采用标准库和字符界面。后续增加走棋记录、复盘和 AI 策略比较。Botzone 使用独立入口，与本地程序共用棋规和 AI。

### 1.2 坐标、布阵与移动

用户输入和终端显示统一为：`x` 表示列，从左向右为 1～5；`y` 表示行，从上向下为 1～5。左上角为 `(1,1)`，右下角为 `(5,5)`。内部使用零下标，并统一按 `board[y][x]` 访问。

按 PDF 第 1.1 节，红方从左上角出发，蓝方从右下角出发：

| 阵营 | 六个三角形出发格，使用显示坐标 | 每次允许的位移 | 获胜角点 |
| --- | --- | --- | --- |
| 红方 | `(1,1) (2,1) (3,1) (1,2) (2,2) (1,3)` | 右 `(1,0)`、下 `(0,1)`、右下 `(1,1)` | `(5,5)` |
| 蓝方 | `(5,5) (4,5) (3,5) (5,4) (4,4) (5,3)` | 左 `(-1,0)`、上 `(0,-1)`、左上 `(-1,-1)` | `(1,1)` |

每方 1～6 号棋子各一枚，每格最多一枚。自动布阵时只打乱六个编号在合法出发格中的顺序；手动布阵时要求输入 1～6 的一个排列。新局允许选择人员方阵营，固定红方先手，并显示先手由人员还是 AI 执掌。

棋子只沿允许方向走一格。目标格有棋子时必须吃掉，包括己方棋子；不提供放置障碍物的操作。

### 1.3 掷骰、选子与结束条件

每回合只掷一次六面骰子：

1. 同号己方棋子仍在，必须选择它。
2. 同号棋子不在，分别寻找比点数小的最大剩余编号、比点数大的最小剩余编号。
3. 两个候选都存在时任选其一；只有一个时只能选它。

每次合法移动后，立即检查行动方是否到达对方角点，或对方是否已无棋子。满足任一条件即结束，否则换对方行动。进入对方其余五个出发格仅按普通移动和吃子处理。正常对局只有胜负。

输入错误、暂停、返回菜单、读取本回合存档均不得重掷。暂停不是跳过回合。读档失败必须保留当前对局。

## 2. Linux 下配置开发环境

### 2.1 工具之间的关系

| 工具 | 作用 | 本项目建议 |
| --- | --- | --- |
| GCC / G++ | 将 C++ 源码编译为程序 | 使用发行版提供、支持 C++17 的版本 |
| CMake | 根据项目描述生成构建规则 | 3.20 或以上，作为本项目最低约定 |
| Ninja | 执行编译、链接和增量构建 | 优先使用；也可选择 Make |
| CTest | 统一运行测试程序 | 随 CMake 使用 |
| GDB | 设置断点、检查崩溃和变量 | 开发阶段使用 |
| Git | 保存代码版本和记录分工 | 建议从第一天开始使用 |

CMake 是构建配置工具，真正编译代码的是编译器。通常需要依次执行“配置 → 构建 → 运行”，修改普通源文件后重新构建即可。使用独立构建目录可以避免生成文件混入源码。[CMake 命令手册](https://cmake.org/cmake/help/v3.20/manual/cmake.1.html)

### 2.2 Ubuntu / Debian 安装示例

以下命令在 Linux 终端运行；若使用 Windows 上的 WSL，应在已安装的 Linux 发行版终端执行。

```bash
sudo apt update
sudo apt install build-essential cmake ninja-build gdb git
```

Ubuntu 的 `build-essential` 包依赖包括 GCC、G++ 和 Make。安装操作遵循系统的 APT 包管理方式。[Ubuntu 软件包说明](https://packages.ubuntu.com/noble/build-essential)、[Ubuntu 包管理文档](https://ubuntu.com/server/docs/how-to/software/package-management/)

检查安装结果：

```bash
g++ --version
cmake --version
ninja --version
ctest --version
gdb --version
git --version
```

确认 CMake 版本不低于 3.20。本文不依赖最新 CMake 特性；如果旧系统仓库版本过低，优先使用学校支持的较新 Linux 环境，或按 [CMake 官方下载说明](https://cmake.org/download/)安装兼容版本。

其他 Linux 发行版通过其包管理器安装相同用途的工具，包名可能不同。下文配置和构建命令在工具安装完成后通用。

### 2.3 先用独立小程序检查环境

在一个新目录中运行下面的 Bash 命令。它只验证编译工具链，不包含游戏逻辑。

```bash
mkdir -p ~/projects/einstein-env-check
cd ~/projects/einstein-env-check

cat > main.cpp <<'EOF'
#include <iostream>
#include <optional>

int main() {
    std::optional<int> dice = 6;
    std::cout << "C++17 ready: " << dice.value() << '\n';
    return 0;
}
EOF

cat > CMakeLists.txt <<'EOF'
cmake_minimum_required(VERSION 3.20)
project(EinsteinEnvCheck LANGUAGES CXX)
add_executable(env_check main.cpp)
target_compile_features(env_check PRIVATE cxx_std_17)
set_target_properties(env_check PROPERTIES CXX_EXTENSIONS OFF)
EOF

cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel 2
./build/env_check
```

预期输出为 `C++17 ready: 6`。这同时验证了 CMake、Ninja、编译器和 C++17 标准库。

`target_compile_features` 用于声明目标需要的语言特性，CMake 会据此选择必要的编译选项。[CMake 官方说明](https://cmake.org/cmake/help/v3.20/command/target_compile_features.html)

### 2.4 游戏项目的常用命令

从包含 `CMakeLists.txt` 的项目根目录执行。启动 CLI 后选 1 开新局，依次选色、选难度（回车默认 Normal），再输入六个编号、`default` 或 `random`。红方先行。人员执蓝时，电脑先掷骰并走棋，随后进入人员回合。

```bash
# 日常开发：保留调试信息
cmake -S . -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug --parallel 2
ctest --test-dir build/debug --output-on-failure
./build/debug/einstein_cli

# 性能评估：启用发布构建优化
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --parallel 2
./build/release/einstein_cli
```

`--parallel 2` 可按机器资源调整。Debug 用于排错，Release 用于比较 AI 速度；性能对比应使用相同构建方式。CTest 会执行注册的测试程序，并可在失败时显示输出。[CTest 命令手册](https://cmake.org/cmake/help/v3.20/manual/ctest.1.html)

如果使用 Make，在一个新的构建目录中将生成器改为 `-G "Unix Makefiles"`。不要在同一个构建目录中混用不同生成器或编译器。

### 2.5 常见问题

| 现象 | 排查与解决 |
| --- | --- |
| `cmake: command not found` | 检查 CMake 是否安装，以及当前终端的 PATH |
| 找不到 C++ 编译器 | 安装 G++，确认 `g++ --version` 正常；必要时新建构建目录并指定 `-DCMAKE_CXX_COMPILER=g++` |
| 找不到 Ninja | 安装 `ninja-build`，或在新构建目录使用 Make |
| 提示找不到源文件 | 项目模板引用的 `.cpp` 尚未创建，或大小写与文件名不一致 |
| `No tests were found` | 检查 `BUILD_TESTING` 是否启用，以及是否注册了测试；没有测试不代表验证通过 |
| 读取不到存档或参数文件 | 相对路径相对于程序启动时的工作目录；界面应显示实际保存位置 |
| 中文乱码 | 源文件保存为 UTF-8，使用 UTF-8 终端与支持中文的字体 |
| 在别的机器运行失败 | 在目标 Linux 环境重新编译；Linux 可执行文件不能直接当作 Windows 程序运行 |

## 3. 架构与文件结构

### 3.1 模块边界

```text
本地终端入口 ── 对局控制 ── 棋规核心
                    ├──── AI 决策 ── 棋规核心
                    ├──── 骰子生成
                    └──── 存档读写

自动对局与训练入口 ─────── AI 决策 + 棋规核心
Botzone 入口（布阵已接通）──── 协议适配 ── AI 决策 + 棋规核心
```

棋规核心不能依赖终端输入输出、文件格式或平台协议。AI 只接收局面和已知骰子，返回行动；真正修改本地对局的是控制模块。训练程序通过同一套规则推进模拟对局。

本地的骰子由本地程序生成。Botzone 入口直接使用裁判走子请求中的 `dice`。AI 的随机探索也不能消耗真实对局的骰子随机数流。

### 3.2 项目目录

```text
einstein/
├── CMakeLists.txt
├── README.md
├── .gitignore
├── include/einstein/
│   ├── types.h                  棋盘、棋子、位置、行动和状态
│   ├── rules.h                  布阵、选子、走法、吃子、胜负
│   ├── game_controller.h        本地对局状态转换
│   ├── dice.h                   六面骰与测试替身
│   ├── storage.h                存档接口
│   ├── console_ui.h             菜单、输入解析、棋盘显示
│   ├── ai.h                     统一决策接口与搜索预算
│   ├── evaluation.h             局面特征、评分和参数
│   └── simulation.h             无界面的自动对局
├── src/
│   ├── core/rules.cpp
│   ├── app/game_controller.cpp
│   ├── app/dice.cpp
│   ├── io/storage.cpp
│   ├── ui/console_ui.cpp
│   ├── ai/ai.cpp                随机基线、贪心和搜索策略
│   ├── ai/evaluation.cpp
│   └── training/simulation.cpp
├── apps/
│   ├── cli_main.cpp             本地程序入口
│   ├── arena_main.cpp           AI 对战评估入口，第 5 阶段
│   └── tune_main.cpp            自动参数调优入口，第 5 阶段
├── adapters/botzone/
│   ├── README.md                裁判协议与联调方式
│   ├── main.cpp                 标准输入输出入口
│   ├── protocol.h               handleRequest 流接口
│   └── protocol.cpp             JSON 转换及阶段分派
├── tests/
│   ├── env_check.cpp            C++17 工具链检查
│   ├── rules_tests.cpp
│   ├── controller_tests.cpp
│   ├── storage_tests.cpp
│   ├── move_tests.cpp           走棋、菜单、布阵与恢复集成测试
│   ├── ai_tests.cpp
│   └── fixtures/botzone_layout.json  红方布阵请求，后续在此补局面与坏存档
├── configs/
│   ├── ai_default.txt           实验与覆盖配置模板（正式三档参数内置为 C++ 常量）
│   └── experiments/             train.txt、validation.txt、test.txt
├── data/
│   ├── games/                   自动对局记录
│   └── metrics/                 胜率、耗时和训练结果
├── saves/                       本地用户存档
├── docs/
│   ├── rules.md                 确认后的课程规则
│   ├── architecture.md          数据与模块关系
│   ├── test_cases.md            验收测试清单
│   └── report.md                实验报告
└── build/                       CMake 生成目录，不提交
```

根目录的 `rules.docx`、`einstein.pdf` 和 `judger.cpp` 是课程原件。裁判作为独立进程用于联调。运行时按需创建 `saves/`、`data/games/` 和 `data/metrics/`，这样新检出的工作目录也能使用。

建议 `.gitignore` 至少包含 `build/`、`saves/` 和自动生成的大量对局记录。默认参数、测试样本、实验配置和报告需要纳入版本管理。

### 3.3 数据结构约定

| 类型 | 主要字段 | 约束 |
| --- | --- | --- |
| `Color` | `Red / Blue` | 用枚举表达阵营 |
| `Difficulty` | `Easy / Normal / Hard` | 用枚举表达本地 AI 难度预设（默认 `Normal`） |
| `Position` | `x, y` | 内部范围 0～4 |
| `Piece` | `color, number` | 编号 1～6 |
| `Board` | `5×5 optional<Piece>` | 空格无棋子，格子是位置的唯一事实来源 |
| `Move` | `from, to` | 不重复保存可从棋盘推导的棋子编号 |
| `GameState` | 棋盘、当前行动方、行动阶段、可选骰子、可选胜者 | 不包含终端和文件流 |
| `Session` | 可选 `GameState`、人员方阵营、`difficulty`（默认 `Normal`）、可选 `selectedPiece` | 暂停与读档保留已选编号与难度，继续后可以直接输入坐标 |
| `SearchBudget`（待实现） | 深度、节点上限、可选时间预算 | 时间使用单调时钟计算 |
| `AiConfig` | 已有 `strategy` 和 `weights`，缩放系数 `scale` 位于权重中 | 待扩展搜索预算、估值噪声、种子与版本信息，以及 Botzone 预设和实验配置覆盖 |

当前实现扫描 25 个格子获取剩余棋子。存档头保持为 `EINSTEIN 1 course_v1`，读取时核验格式与规则版本。

### 3.4 逐文件开发清单

公共类型和函数声明放在 `include/einstein/`，调用方用 `#include "einstein/模块名.h"` 引入接口，实现放在对应的 `.cpp`。Botzone 私有接口随适配器放置。下表“已有”列对应当前能编译的代码，“下一步”列给出拟新增的接口及调用责任。

| 文件（头文件 → 实现） | 已有 | 下一步要实现的方法、输入输出和调用方 |
| --- | --- | --- |
| `types.h` | 棋盘、棋子、位置、行动、阶段和会话类型齐备。`Difficulty` 含三档，`Session::difficulty` 默认为 Normal | 后续按走法比较需要补充位置和行动的值相等判断。 |
| `rules.h` → `src/core/rules.cpp` | `initializeBoard` 校验排列并建盘，`sampleLayout` 生成随机排列。`generateLegalMoves(game)` 复用 `getSelectablePieces` 和 `validateMove` 枚举合法步。`applyMove` 在副本上移动、记录吃子，并调用 `checkWinner` 判定终局或换方 | 本阶段已完成。 |
| `dice.h` → `src/app/dice.cpp` | `rollDice(engine)` 均匀取 1～6，控制器通过回调取点。CLI 为骰子、布阵和策略分别创建随机引擎 | 本地回合已接通。 |
| `game_controller.h` → `src/app/game_controller.cpp` | `startNewGame` 接收难度，校验成功后建局，红方先行。`rollIfNeeded` 复用本回合骰子。`submitHumanMove` 和 `playAiTurn` 分别处理人员和电脑回合，均通过 `applyMove` 提交走法，成功后更新会话并清空选子。电脑选步回调接收已掷骰局面和会话难度 | 本地回合已接通。 |
| `console_ui.h` → `src/ui/console_ui.cpp`、`apps/cli_main.cpp` | 六项菜单、选色、`promptDifficulty`、三种人员布阵和暂停续局均已接通。`playSession` 接受选子及坐标输入，显示难度，回显电脑点数、棋子、起终点及吃子，并刷新棋盘 | 电脑现用顺序布阵，后续在开局处接入 `chooseAiLayout`。 |
| `storage.h` → `src/io/storage.cpp` | `readSaveHeader`、`saveSession`、`loadSession` 和内部 `validateSession` 已实现。存档保存棋盘、人员方、行动方、阶段、骰子、已选编号、胜者及 `DIFFICULTY`。校验后写同目录临时文件再替换，读取成功才替换会话 | 本阶段已完成。缺失或非法的难度字段按坏档处理。 |
| `evaluation.h` → `src/ai/evaluation.cpp` | `distanceToGoal` 求目标角距离。`extractFeatures` 收集双方棋子位置，由 `measureSide` 按六个骰面计算选中概率，得到第 6.2 节四项特征的双方差值。`evaluate` 对终局返回 ±1，对非终局返回加权和经 `tanh` 缩放的分值 | Easy 已使用，后续供 Normal 和 Hard 搜索叶节点及调参复用。 |
| `ai.h` → `src/ai/ai.cpp` | `makeAiConfig(difficulty)` 选取策略，`chooseMove(game, config, engine)` 分派给 `chooseRandomLegalMove` 或 `chooseGreedyMove`。`chooseRandomMove` 从候选行动中均匀抽取，供随机基线及 Greedy 同分选步复用 | 实现 Normal 浅层搜索、Hard 迭代加深与预算保护，补充搜索统计、`makeBotzoneAiConfig()`、`chooseAiLayout` 和实验配置读取 `loadAiConfig`。 |
| `simulation.h` → `src/training/simulation.cpp` | 当前为空实现占位（`sampleLayout` 位于 `rules.cpp`） | 实现 `playGame(scenario, redAI, blueAI)`，用模拟器私有骰子逐步调用 `chooseMove`、`applyMove`，输出胜者、走子记录、节点与耗时统计；实现 `runPairedMatches` 在相同布局和预生成骰序列上交换双方执色并汇总指标。 |
| `apps/arena_main.cpp`、`apps/tune_main.cpp` | 两个入口均提供 `--help` | Arena 的 `main` 解析第 7.5 节参数（含对手池配置），调用 `runPairedMatches` 导出 CSV。Tune 的 `main` 在训练与验证场景上执行多候选筛选与局部调优，并将入选配置写入独立文件。工具之间通过模拟库共享逻辑。 |
| `adapters/botzone/main.cpp`、`protocol.h`、`protocol.cpp` | `main` 将三个标准流交给 `handleRequest`，后者解析一行布局请求并返回顺序排列 | 在 `protocol.cpp` 完善布局字段校验并接入 `chooseAiLayout(Difficulty::Hard, ...)`；增加 `decodeMoveRequest` 和 `encodeMove`，将完整棋盘、`color`、`dice` 转成 `NeedMove` 状态，交给 `makeBotzoneAiConfig()` 与 `chooseMove` 决策后再转回行列。协议错误走诊断流，标准输出留给 JSON。按第 8 节使用独立裁判验证。 |

### 3.5 调用顺序与状态所有权

- **新局已接通。** `runConsole` 依次调用 `promptHumanColor`、`promptDifficulty`、`promptLayout`，再由 `startNewGame → initializeBoard` 建盘。人员布局按所选阵营传入，电脑使用 `orderedLayout`。设置中途返回菜单会保留原会话。
- **掷骰与选子已接通。** 人员回合由 `playSession`、电脑回合由 `playAiTurn` 调用 `rollIfNeeded`，需要新点数时才经回调调用 `rollDice`。UI 通过 `getSelectablePieces` 取得人员候选，将合法选择保存在 `session.selectedPiece`。
- **人员移动。** 显示候选后走 `parseMove → submitHumanMove → applyMove → validateMove / checkWinner`。失败时返回错误给 UI，仍等待同一方使用原骰子重试。合法非终局后继由规则层切换行动方、清空骰子；控制器直接接收结果，避免切换两次。
- **电脑走棋已接通。** `playSession → playAiTurn → chooseAiMove`。CLI 的选步回调调用 `makeAiConfig(session.difficulty)` 对应的配置工厂，再用 `chooseMove` 选步。控制器用 `applyMove` 提交实际走法并返回回显信息。训练入口 `playGame` 和 Botzone 走子分支仍待接入同一决策接口。
- **保存与继续已完成。** 菜单调用 `saveSession / loadSession`，选子及坐标提示处也可保存。读档恢复难度；`NeedMove` 沿用原骰子，人员已选子时直接输入坐标，轮到电脑时自动走棋。`Finished` 显示结果。

### 3.6 测试、配置与记录文件

| 路径 | 当前用途及后续写入内容 |
| --- | --- |
| `tests/env_check.cpp`、`tests/rules_tests.cpp` | 检查 C++17 环境、初始布局与可复现的随机布阵、选子规则及非法骰值。红蓝镜像局面覆盖边界、替补候选及可吃己子的合法走法枚举。 |
| `tests/controller_tests.cpp`、`tests/storage_tests.cpp` | 控制器测试覆盖新局难度、骰子复用、电脑回合决策回调和非法走法。存档测试覆盖存档头、三档难度往返及缺失或非法难度字段。 |
| `tests/move_tests.cpp` | 覆盖走法、吃子、胜负、换方、难度选择与取消、红蓝布阵、电脑先手与应手回显、暂停续局，以及读档后沿用已选棋子或电脑原骰子完成走棋。 |
| `tests/ai_tests.cpp`、`tests/fixtures/` | 已覆盖随机合法走法、四项特征、双方评分视角、终局分值、Easy 到角或清子获胜、同分容差及难度分派。搜索预算回退待测。已有 Botzone 布阵样例，走子样例和异常存档样本待补。 |
| `configs/ai_default.txt`、`configs/experiments/{train,validation,test}.txt` | 默认参数是手工起点；每份场景文件先给出一行布局、骰子、策略种子。后续由 Arena/Tune 读取，扩展为互不重叠的三套场景。当前示例数量只用于打通流程。 |
| `saves/`、`data/games/`、`data/metrics/` | 存档层写可恢复会话；模拟器写逐步记录；Arena/Tune 写聚合指标。它们是运行时输出目录，启动写入前创建。 |
| `docs/{rules,architecture,test_cases,report}.md` | 分别维护规则依据、实际模块设计、可复现验收记录和课程报告。报告随实现补充算法、实测结果、分工和 AI 工具使用情况。 |
| `adapters/botzone/README.md`、根目录 `README.md` | 前者记录协议联调入口；后者维护从干净环境构建、本地运行与裁判编译命令。 |

## 4. 棋规、状态机与实现要素

### 4.1 核心函数

| 函数 | 输入与输出 | 要点 |
| --- | --- | --- |
| `initializeBoard` | 两方编号排列 → 棋盘 | 校验排列、出发区域和重复编号 |
| `getSelectablePieces` | 棋盘、行动方、骰子 → 候选编号 | 只处理编号规则 |
| `generateLegalMoves` | 只读 `GameState` → 合法行动集合 | 在有骰子的 `NeedMove` 阶段按候选棋子枚举三方向并校验 |
| `validateMove` | 状态、行动 → 成功或具体错误 | 与生成合法走法的规则一致 |
| `applyMove` | 状态、合法行动 → 新状态与吃子信息 | 允许吃己方；失败不修改状态 |
| `checkWinner` | 移动后棋盘、刚行动方 → 可选胜者 | 到达角点或对方无子立即结束 |
| `chooseMove` | 只读状态、AI 配置、策略随机引擎 → `std::optional<Move>` | 使用本回合已有骰子，搜索统计待扩展 |

提供带校验的公开移动入口；搜索中如需使用内部快速路径，也要限制在已经生成的合法行动上。不要让 UI、AI 和训练模块分别实现一套吃子或选子规则。

### 4.2 行动阶段

使用三个阶段：`NeedRoll`、`NeedMove`、`Finished`。没有对局由 `Session` 中的空状态表示，菜单显示状态不与棋局阶段混为一谈。

```text
新局 → NeedRoll
NeedRoll → 生成一次骰子 → NeedMove
NeedMove → 非法输入 → NeedMove（全部棋局状态保持不变）
NeedMove → 合法移动 → 立即判断胜负
                         ├─ 已获胜 → Finished
                         └─ 未获胜 → 切换行动方、清空骰子 → NeedRoll
```

阶段约束：`NeedRoll` 没有已掷骰子；`NeedMove` 的骰子为 1～6；`Finished` 有胜者，不接受后续行动。终局骰子可清空，最后一步信息单独保留在记录中。

控制模块提供 `rollIfNeeded(Session&, const std::function<int()>& nextRoll)`，返回 `std::optional<int>`。在 `NeedRoll` 时调用回调一次，点数有效才更新会话；在 `NeedMove` 时返回已保存的点数。空会话、终局或回调给出非法值时返回空值。读取存档后按恢复的阶段继续，不能无条件调用掷骰操作。

### 4.3 终端交互

主菜单包含开始新局、继续游戏、保存游戏、读取存档、操作说明和退出。无活动对局时，继续和保存给出提示。对局中支持输入 `x1 y1 x2 y2`，以及返回菜单、保存等命令。

**三档自选难度交互**：在“1. 开始新局”流程中（选色之后、布阵之前），提示玩家选择本局 AI 难度：

- `1. Easy（简单贪心）`
- `2. Normal（浅层搜索，默认推荐，约 55 开）`
- `3. Hard（竞赛级深度搜索）`

输入 `1`/`2`/`3` 或直接回车选择默认 `Normal`；同时支持 `menu`（返回主菜单并保留原有会话）与 `quit`（退出程序）。输入其他内容应提示错误并重新输入。对局中每次显示棋盘时附上当前阵营、人员/AI 身份、**当前难度**、骰子和候选编号。轮到电脑行动时，须回显本回合骰子点数、移动的棋子编号、起终点坐标 `(x1,y1) -> (x2,y2)`、吃子结果（如有）及更新后的棋盘。

建议使用 `std::getline` 读取整行，再进行严格解析；拒绝缺少参数、多余参数、非数字、超范围等输入。遇到输入结束应正常退出或回到可控状态，不进入无限错误循环。

错误提示应具体，例如“该棋子不在本回合可选范围”或“红方只能向右、下、右下移动一格”。

### 4.4 存档和恢复

使用带版本号的文本格式（存档头保持 `EINSTEIN 1 course_v1`），内容包括格式版本、规则标识、25 格棋盘、当前行动方、人员与 AI 阵营、**AI 难度（`DIFFICULTY`）**、行动阶段、骰子和游戏结果。完整搜索参数配置仍与存档解耦，避免存档绑定本地调参文件。

读取必须分三步：读入临时对象、完整校验、成功后替换当前对局。检查棋子编号范围、同阵营编号唯一、阵营合法、双方身份互补、`DIFFICULTY` 存在且取值合法（仅限 `Easy`/`Normal`/`Hard`）、阶段与骰子一致，以及棋盘与终局标记一致。非终局不能出现一方已经无子或已达获胜角点的矛盾状态。

解析失败、文件不存在、不支持的版本和非法内容均应返回可读错误。保存时检查写入和关闭是否成功；可先写入同目录临时文件，再在成功后替换目标文件，降低中途写坏已有存档的风险。

课程要求恢复当前骰子，不要求恢复未来骰子序列。若扩展支持完全复现未来随机过程，应另行序列化完整随机引擎状态，不能仅保存一个最初种子就宣称实现了中途续接。

## 5. CMake 构建与模块链接

可执行构建定义在根目录 [CMakeLists.txt](CMakeLists.txt)。新增实现文件要加入所属目标，调用方包含公共头文件并链接库。编译选项由 `einstein_options` 统一传递。

| 目标 | 链接依赖 | 可验证的入口 |
| --- | --- | --- |
| `einstein_core`、`einstein_ai` | core 提供公共头文件；AI 链接 core | 规则测试与 AI 测试 |
| `einstein_app`、`einstein_cli` | app 链接 core 和 AI；CLI 通过 app 使用新局控制与规则 | `./build/debug/einstein_cli` 进入主菜单 |
| `env_check`、五个模块与集成测试程序 | CTest 注册环境、规则、控制、存档、AI、走棋六项测试 | 按第 2.4 节构建并运行 CTest |
| `einstein_sim`、`einstein_arena`、`einstein_tune` | 模拟库链接 AI，两个入口链接模拟库 | 打开 `EINSTEIN_BUILD_TRAINING` 后分别运行两个入口的 `--help` |
| `einstein_botzone` | 单独链接 AI 和 `JsonCpp::JsonCpp` | 打开 `EINSTEIN_BUILD_BOTZONE` 后输入布局样例 |

两个可选开关默认关闭。可在独立目录一次检查全部目标：

```bash
cmake -S . -B build/all -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DEINSTEIN_BUILD_TRAINING=ON -DEINSTEIN_BUILD_BOTZONE=ON
cmake --build build/all --parallel 2
ctest --test-dir build/all --output-on-failure --no-tests=error
./build/all/einstein_botzone < tests/fixtures/botzone_layout.json
./build/all/einstein_arena --help
./build/all/einstein_tune --help
```

## 6. AI 算法路线

### 6.1 三档难度定位与演进路线

当前已接通 RandomLegal 和 Easy。下表列出各档目标算法，Normal 与 Hard 的搜索及棋力验证待完成。

| 方案 / 档位 | 算法内核 | 是否需要训练 | 项目定位与目标 |
| --- | --- | --- | --- |
| `RandomLegal` | 均匀随机合法走法 | 否 | 流程检查、最低强度测试基线 |
| `Easy` | 简单贪心（`Greedy`，Depth 1） | 否（手工初值即可） | 本地入门难度、第一版可解释基线 |
| `Normal`（本地默认） | 浅层 Expectiminimax（Depth 2） | 轻量调参 + 人机校准 | **本地主力难度，目标与普通人类玩家 55 开** |
| `Hard`（Botzone 主体） | 深层迭代加深 Expectiminimax（Depth 3～4+、热路径优化、等价骰面合并、可选置换表/剪枝、优势布阵） | 持续迭代调优与压测 | **核心用于 Botzone 机器对战精益求精**；本地亦作为最高自选难度开放（设交互时限） |
| 学习型价值模型 | 数据采集 + 线性/浅层模型 | 需要数据与训练 | 完成主线与 Botzone 后的纯选做研究扩展 |

本地的 `Easy` 与 `Normal` 重在**交互流畅、棋力符合人类直觉且可玩性高**；工程优化、深层搜索、布阵筛选与精细调参的重心集中投入在用于 Botzone 参赛的 `Hard` 引擎上。

### 6.2 评分函数与特征设计

**已实现 RandomLegal 和 Easy Greedy。** RandomLegal 从全部合法行动中均匀取一步。Greedy 在副本上逐步试走，从原行动方视角评价后继局面，在与最高分相差小于 `1e-6` 的走法中均匀选取。终局胜分高于默认权重下的所有非终局分值，因此有立即获胜步时优先取胜。

所有搜索叶节点先判断终局：己方胜直接返回 `+1.0`，对方胜直接返回 `-1.0`。非终局时，先在 $O(6)$ 时间内一次扫描算出每枚存活棋子的**有效被选中概率 $p_i \in [0,1]$**（枚举骰子 $1\dots 6$：同号存活给该子加 $1/6$；缺失时若仅一侧有存活子则该侧候选加 $1/6$，两侧都有则各加 $1/12$，恒满足 $\sum p_i = 1$）。基于 $p_i$ 定义以下四项均处于 $[-1, 1]$ 的低开销特征：

| 特征键 | 数学定义（从评价方 `perspective` 出发） | 设计意图与说明 |
| --- | --- | --- |
| `expected_progress` | 单子进度 $\text{prog}(pos) = \frac{4 - \text{distanceToGoal}(pos)}{4} \in [0,1]$；计算己方与对方的 $\sum p_i \cdot \text{prog}(pos_i)$ 之差 | **核心特征**。用真实被选中概率加权推进度，天然体现“吃掉挡路或落后己子以提高主力高推进棋子选中概率”的核心战术 |
| `threat_diff` | 计算双方 $\max_i \big(\text{prog}(pos_i)^2 \cdot (0.5 + 0.5\,p_i)\big)$ 之差 | **领跑威胁差**。避免平均进度掩盖“对方单兵已兵临城下”的急性威胁 |
| `win_in_one_diff` | 枚举 6 个骰面：若候选子中存在 `distanceToGoal == 1`，或对方仅剩 1 子且该候选子一步可吃掉，即计该骰面必胜；除以 6 后取己方与对方之差 | **一步必胜机会差**。直接依据格点坐标与剩余子数以 $O(1)$ 计算，**不在搜索叶节点调用 12 次 `generateLegalMoves`** |
| `material_diff` | $\frac{\text{my\_count} - \text{opp\_count}}{6}$ | **子力差**。爱因斯坦棋中少子常提升机动性，因此**允许调参时该权重为负值或 0** |

> [!NOTE]
> 不将 `turn`（行动方信息）作为固定深度 Expectiminimax 与 `Greedy` 的调参特征：在同一固定搜索深度下，所有非终局叶节点的当前行动方完全相同，该特征为常量且只徒增一个无效自由度（仅在未来扩展异深度截断或监督学习时才需要）。

非终局静态评分采用归一化线性加权和经 `tanh` 压缩：

$$\text{evaluate} = \tanh\Big(\text{scale} \cdot \sum_k w_k f_k\Big), \quad \text{约束 } \sum_k |w_k| = 1$$

Easy 已使用手工起步权重 `expected_progress=0.45, threat_diff=0.25, win_in_one_diff=0.30, material_diff=0.00` 与 `scale=1.60`。在这组权重下，非终局评分的绝对值最多为 `tanh(1.60)`（约 0.922）。Normal 与 Hard 的权重待相应深度的搜索实现后分别调优。

### 6.3 含骰子概率的搜索：Normal 浅层搜索与 Hard（Botzone）精益求精（待实现）

由于游戏包含随机掷骰，使用带机会节点的极大极小搜索（Expectiminimax）：己方决策取最大值，对手决策取最小值，尚未掷出的骰子取六面均值（[Berkeley CS188 Expectimax 说明](https://inst.eecs.berkeley.edu/~cs188/textbook/games/expectimax.html)）。搜索深度按“实际走了几步棋（ply）”计数，掷骰不扣深度，并统一从根节点 AI 视角评价。

#### 核心搜索优化与伪代码

1. **等价骰面合并（零误差提速 2～6 倍）**：在 `NeedRoll` 机会节点，若多个骰面映射出完全相同的可选棋子集合（`getSelectablePieces` 结果相同），只需搜索一次并按出现次数加权求和。中残局往往只有 2～3 组等价类，数学结果与展开 6 次完全一致。
2. **迭代加深与严格的预算中止保护**：根节点从 `depth = 1` 逐步加深至 `max_depth`。搜索前先保底保留第一个合法步（或直接返回唯一合法步 / 一步立即获胜步）；搜索中一旦节点数或单调时钟耗尽预算，立即置位 `aborted = true` 并层层快速退出，**彻底丢弃未完成层的结果，仅采纳最近完整完成一层的决策**，杜绝半截搜索污染根节点期望值。
3. **平局打破**：若多个走法估值差距小于 `1e-6`，用独立的策略随机引擎均匀打破平局，防止 AI 在等价局面上机械重复。

```text
chooseMove(root_state, config, rng):
    legal = generateLegalMoves(root_state)
    if legal.size() == 1: return legal[0]
    for move in legal:
        if applyFast(root_state, move).winner == root_state.turn: return move

    best_move = legal[0]
    for depth = 1 to config.budget.max_depth:
        aborted = false
        best_val = -inf
        candidates = []
        for move in orderMoves(root_state, legal):
            next = applyFast(root_state, move)
            val = expectiminimax(next, depth - 1, root_state.turn, aborted, budget)
            if aborted: break
            if val > best_val + 1e-6:
                best_val = val
                candidates = [move]
            else if abs(val - best_val) <= 1e-6:
                candidates.push_back(move)
        if aborted: break
        best_move = pickRandom(candidates, rng)   // 仅在整层完整完成后更新
    return best_move

expectiminimax(state, remaining_moves, root_color, aborted, budget):
    if budgetExhausted(budget): aborted = true; return 0
    if state.winner: return state.winner == root_color ? +1.0 : -1.0
    if remaining_moves == 0: return evaluate(state, root_color, config)

    if state.phase == NeedRoll:
        total = 0.0
        for (representative_dice, multiplicity) in groupEquivalentDice(state):
            child_val = expectiminimax(withDice(state, representative_dice),
                                       remaining_moves, root_color, aborted, budget)
            if aborted: return 0
            total += multiplicity * child_val
        return total / 6.0

    legal = generateLegalMoves(state)
    best = (state.turn == root_color) ? -inf : +inf
    for move in orderMoves(state, legal):
        child_val = expectiminimax(applyFast(state, move),
                                   remaining_moves - 1, root_color, aborted, budget)
        if aborted: return 0
        best = (state.turn == root_color) ? max(best, child_val) : min(best, child_val)
    return best
```

#### Normal 与 Hard 的差异化实现重点

- **Normal（本地默认，浅层搜索）**：
  - 固定 `max_depth = 2`（己方 1 步 + 对手 6 面骰应手，约 50～60 个叶节点，Release 下 `< 0.5 ms`）。
  - 仅开启等价骰面合并，不引入置换表与复杂剪枝，代码简单稳健、瞬时响应。
  - 在 `AiConfig` 中支持可选的根节点估值微弱噪声 `noise`（默认 `0.0`，仅在需要微调与玩家 55 开体感时启用）：对根节点各合法步估值加入 `[-noise, +noise]` 均匀扰动再选最大值，保持基础战术不犯蠢的同时提供适度波动。

- **Hard（Botzone 竞赛级引擎，精益求精）**：
  - **热路径零堆分配数据结构**：在 AI 搜索内部使用紧凑棋盘表示（如存双方 1～6 号棋子的坐标数组或位编码）及栈上定长走法数组（`std::array<Move, 6>`），避免在递归中频繁分配 `std::vector`，成倍提升每秒搜索节点数（NPS）。
  - **更深迭代加深与残局深化**：开局/中局稳定完成 `Depth 3 ～ 4`；进入残局棋子减少后，等价骰面骤降，迭代加深自动在预算内突破至 `Depth 5 ～ 8` 甚至直接算穿终局。
  - **走法排序与置换表**：根节点及内部节点按“吃子 / 靠近目标角”排序；若搜索深度达到 Depth 4+，可启用紧凑置换表（键至少包含 25 格紧凑编码、行动方、骰子/阶段、剩余深度），提升重复局面命中率。
  - **机会节点边界剪枝（可选进阶）**：基于全局值域严格位于 `[-1, 1]` 的特性，可进一步引入 Expectimax 专用的 Star1 / Star2 边界剪枝（**普通极大极小 Alpha-Beta 不能直接套用到机会节点**），开启前须用回归测试确认剪枝版与无剪枝 Expectiminimax 在所有采样局面上返回完全一致的估值。
  - **严格单步预算控制**：Botzone 模式下根据平台单步/全局时限动态分配单步时间上限（例如留足安全余量的 `300 ms ～ 800 ms`）与节点上限；本地玩家自选 `Hard` 时可设较短时限（如 `300 ms`）兼顾强棋力与交互流畅度。

### 6.4 AI 布阵策略

人员随机布阵已接入 CLI。本地电脑和 Botzone 布阵响应目前均使用顺序排列，以下分档布阵策略待实现。

- **`Easy` / `Normal`（本地对局）**：使用 `sampleLayout(layoutEngine)` 生成合法随机布阵（或从均衡模板池随机抽取），避免玩家摸清固定套路、提升每盘对弈新鲜感。
- **`Hard`（Botzone 参赛与本地最高难度）**：结合出发区几何特性（例如红方显示坐标 `(2,2)` 即内部/平台坐标 `[1,1]` 格是唯一到目标角 `[4,4]` 仅需 3 步的格位，主对角线位置易快速突进，边缘格位易灵活避让/自吃）并通过 `einstein_arena` 大规模配对评估筛选优势布局模板池，每次比赛从 Top 模板中加权随机选用，兼具强度与防针对性。

## 7. AI 如何训练与验证

### 7.1 双轨训练目标

训练体系用纯 C++（`einstein_arena` 与 `einstein_tune`）围绕两个明确且分离的目标展开：

1. **Normal 轻量校准轨道**：以极低时间成本验证评估函数与 Depth 2 搜索正常有效，并将本地默认难度校准到**与普通人类玩家约 55 开**，不过度追求“碾压”。
2. **Hard / Botzone 精益求精轨道**：持续投入在搜索工程优化（NPS 与可完成深度）、深层权重调优、优势布阵筛选以及 Botzone 实战日志复盘上，追求比赛胜率最大化。

### 7.2 自动对局器、步数上界与配置规范

无界面自动对局器 `einstein_arena` 使用与线上完全一致的 `rules.cpp` 推进比赛，必须区分三套独立随机流（布局随机、骰子随机、策略打破平局随机），并直接保存每组场景的真实布阵与预生成骰子序列，避免不同编译器下 `std::mt19937` 分布实现差异导致不可复现。

- **严格步数上界与无死循环保障**：爱因斯坦棋红方只能向右/下/右下、蓝方只能向左/上/左上移动，任意合法步均使移动棋子的曼哈顿坐标和严格单调推进（红方 `x+y` 至少 `+1`，蓝方 `x+y` 至少 `-1`），单方全部 6 子最大步数之和不超过 36 步，因此一盘完整对局总回合数严格小于 **80 步**。每组实验场景只需预生成 **100 步骰子序列**即可确保绝对够用且不可能陷入无限循环。
- **配对评估机制**：每个场景固定跑两盘（第 1 盘 A 红 B 蓝，第 2 盘 B 红 A 蓝），使用完全相同的双方初始布局与按行动步索引的预生成骰子序列；该场景记分 $s_i \in \{0, 0.5, 1\}$（两盘全胜记 1，一胜一负记 0.5，全负记 0）。预生成骰子仅由模拟器读取，严禁泄露给 AI。
- **记录指标**：每盘记录规则版本、特征版本、双方配置、先手、胜者、步数、总节点数、单步 P50/P95/P99/Max 耗时、非法步数（必须为 0）与超预算次数，并支持导出 CSV。

#### 配置文件与场景集约定

`configs/ai_default.txt` 及调优输出文件采用统一键值对文本格式，覆盖策略、预算与权重，确保工具链与测试可无歧义解析：

```ini
rule_version=course_v1
feature_version=2
strategy=Expectiminimax
depth=2
max_nodes=0
time_limit_ms=0
noise=0.00
scale=1.60
expected_progress=0.45
threat_diff=0.25
win_in_one_diff=0.30
material_diff=0.00
```

`configs/experiments/` 下维护三份**完全互不重叠**的配对场景文件（`train.txt`、`validation.txt`、`test.txt`），每行记录 `layout_seed dice_seed strategy_seed`（或由 `arena_main` 根据场景种子统一预展开布局与 100 步骰列）。评估对手通过命令行 `--opponent` 显式指定（可重复传入构成对手池）。

### 7.3 分阶段训练与校准流程

训练前必须先通过全部规则、控制器与存档测试。随后按以下四阶段推进：

1. **阶段 A：基准阶梯验证（无须调参，验证正确性与强度梯度）**
   - 在 `validation.txt`（扩充至 **500 组配对 = 1,000 盘**）上用手工起步权重让 `RandomLegal`、`Easy (Greedy)`、`Normal (Depth 2)`、`Hard (Depth 3+)` 两两配对对抗。
   - 验收标准：非法步为 0，单步耗时符合预期（`Normal` < 1 ms，`Hard` 满足设定时限），胜率呈现清晰的 `RandomLegal < Easy < Normal < Hard` 单调阶梯。

2. **阶段 B：Normal 轻量权重调优（Depth 2）**
   - 原先“200 盘下做 `±0.05` 随机爬山”受随机误差影响过大（200 盘标准误约 3%，微小权重改动无法分辨）。改用**粗筛 + 局部细化**策略，全程强制权重满足 $\sum |w_k| = 1$：
     - **粗筛**：生成 15～25 组跨度较大的代表性权重（`expected_progress ∈ [0.30, 0.65]`、`threat_diff ∈ [0.10, 0.40]`、`win_in_one_diff ∈ [0.15, 0.45]`、`material_diff ∈ {-0.10, 0.00, +0.10}`），在 `train.txt`（**300 组配对 = 600 盘**）上对战对手池（50% `Easy` + 50% `Normal 手工基线`）。
     - **局部细化与验证**：取粗筛 Top 3 组合，以 `0.10` 步长做坐标微调生成约 10 组候选，在 `validation.txt`（**500 组配对 = 1,000 盘**）上直接与 `Normal 手工基线` 配对对抗选优。
     - **独立终测**：将优胜权重放到从未参与调参的 `test.txt`（**1,000 组配对 = 2,000 盘**）评估，按配对得分 $s_i \in \{0, 0.5, 1\}$ 直接计算胜率均值与 95% 置信区间（$\bar{s} \pm 1.96 \cdot \text{SE}$），确认稳定不弱于基线才固化。

3. **阶段 C：Normal 人机 55 开体感校准**
   - 在本地 CLI 启用 `Normal` 试玩 10～20 盘（红蓝各半）：
     - 若人类玩家胜率明显偏高（> 65%），检查特征权重或微调至 Depth 3（设短时间预算）；
     - 若 AI 过于犀利导致人类玩家胜率偏低（< 35%），**无需改搜索算法代码**，只需在 `Normal` 内置配置中适当上调 `noise`（例如 `0.03 ～ 0.08`）轻微柔化根节点选步，复测直至人类胜率稳定在 **45% ～ 55%** 区间。

4. **阶段 D：Hard（Botzone）精益求精持续迭代**
   - 专门面向 Botzone 评分与比赛名次，围绕 `Hard` 引擎循环推进四项打磨：
     1. **搜索速度与深度压测**：在 Release 下统计热路径优化、等价骰面合并、走法排序与（可选）置换表/边界剪枝后的 NPS 与 P95/P99/Max 耗时，在严格不超平台时限的前提下争取稳定搜到更深层数；
     2. **深层搜索权重精调**：在 Depth 3/4 与真实时间预算条件下重新执行 `einstein_tune` 筛选 + 独立 2,000 盘校验（允许引入专门针对攻杀或残局的权重偏好）；
     3. **优势布阵模板筛选**：使用 `einstein_arena` 对候选经典布局做配对赛评估，筛选并验证高胜率布阵池；
     4. **实战复盘回归**：收集 Botzone 平台有效对局日志，用本地复盘脚本分析关键失误局面，转化为固定单元测试与校验样本持续改进。

### 7.4 可选研究扩展：学习型价值函数

本节仅作为**完成本地三档对弈与 Botzone `Hard` 参赛调优之后的纯选做扩展**，不阻塞主线交付。

若希望尝试数据驱动估值，可在 `Hard` 搜索完成后利用它自对弈产生完整棋局，按“整盘对局”划分训练集与测试集（避免同一盘相邻局面泄露），在红方固定视角下对抽样局面用 `v = tanh(w·x + b)` 最小化终局误差 $(v - z)^2$（需保留 `turn` 作为特征；用于蓝方时取相反数），最后放入搜索叶节点在相同时间预算下与手工/调参权重做 2,000 盘独立对照。只有确认在未见对局上显著更强时才采用。

### 7.5 计划中的训练命令与内置常量约定

以下是 `einstein_arena` 与 `einstein_tune` 的待实现命令行接口（`--games` 指总盘数，配对评估要求为偶数）：

```bash
cmake -S . -B build/train -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DEINSTEIN_BUILD_TRAINING=ON
cmake --build build/train --parallel 2

# 1. 在验证集上对比 Normal 候选与基线（配对 1000 盘）
./build/train/einstein_arena \
  --candidate configs/ai_default.txt \
  --opponent configs/ai_easy.txt \
  --suite configs/experiments/validation.txt \
  --games 1000 \
  --output data/metrics/normal_vs_easy.csv

# 2. 对 Normal 或 Hard 进行自动调参（训练与验证场景分离，输出到独立候选文件）
./build/train/einstein_tune \
  --initial configs/ai_default.txt \
  --opponent configs/ai_normal_baseline.txt \
  --train-suite configs/experiments/train.txt \
  --validation-suite configs/experiments/validation.txt \
  --train-games 600 \
  --val-games 1000 \
  --output configs/ai_candidate.txt

# 3. 独立终测（2000 盘，仅在候选版本冻结后运行）
./build/train/einstein_arena \
  --candidate configs/ai_candidate.txt \
  --opponent configs/ai_normal_baseline.txt \
  --suite configs/experiments/test.txt \
  --games 2000 \
  --output data/metrics/final_eval.csv
```

> [!IMPORTANT]
> **零外部文件依赖约定**：训练与调优完成并经过 `test.txt` 独立验证后，最终选定的 `Easy`、`Normal`、`Hard`（含 Botzone 专用预算与优势布阵池）参数全部直接编译为 C++ 常量（`makeAiConfig(Difficulty)` / `makeBotzoneAiConfig()`）。这样无论助教在本地验收还是在 Botzone 沙箱运行单二进制，均**无需读取外部配置文件即可开箱即用**；外部参数文件仅在离线实验对比与调参时覆盖使用。

## 8. Botzone 接口预留

### 8.1 裁判协议和坐标换算

Botzone 适配器通过标准输入读取一行 JSON 请求，通过标准输出写一行 JSON 响应。平台玩家 0 执红，玩家 1 执蓝。两个阶段复用本地棋规与 AI，分别处理布阵和移动。协议见 [einstein.pdf](einstein.pdf) 第 3 节，实现见 [judger.cpp](judger.cpp)。

| 阶段 | 裁判请求 | Bot 响应 |
| --- | --- | --- |
| 布阵 | 同时向双方发送 `phase="layout"`、`color` 和有序的六格 `region` | 返回 `layout` 数组，把 1～6 的一个排列依次放入 `region`；也可返回字典序排列编号 `code`（0～719） |
| 走子 | 向行动方发送 `phase="move"`、`color`、`dice`、完整 `board`、布局编号及上一步坐标 | 返回整数字段 `x0,y0,x1,y1`，分别表示起点行、起点列、终点行、终点列 |

平台坐标为零下标的 `[行,列]`，本地显示坐标为一下标的 `(x列,y行)`。本地从 `(2,1)` 移到 `(3,2)` 时，走子响应为 `{"x0":0,"y0":1,"x1":1,"y1":2}`。平台棋盘以正数表示红子、负数表示蓝子、0 表示空格。

本地非法输入允许在同一骰子下重试。裁判对单方非法布局、无法解析的走子响应或非法走子判负；双方布局均非法时双方均负。

### 8.2 开发顺序

1. **接通布阵。** 在 `adapters/botzone/main.cpp` 读取一行请求，按 `phase` 分派，向标准输出写一行紧凑 JSON。将 JSON 解析、校验和序列化放进 `protocol.cpp`。第一版可固定回答 `{"layout":[1,2,3,4,5,6]}`（与 `{"code":0}` 等价）；正式参赛时调用 **`chooseAiLayout(Difficulty::Hard, layoutEngine)`** 从第 6.4 节筛选出的优势布阵模板池中选取排列，并按 `region` 顺序输出。
2. **把走子请求转换为局面。** 从 `board[r][c]` 读取 5×5 个整数，按符号还原阵营、按绝对值还原编号，内部位置取 `Position{x=c, y=r}`。用请求的 `color` 和 `dice` 建立 `NeedMove` 状态。`red_code`、`blue_code` 是双方的初始布局编号，`opp_code` 是对手的编号。`lastx0,lasty0,lastx1,lasty1` 描述对手上一步，红方第一步收到的四个值均为 `-1`。当前棋盘已包含上一步的结果，可直接用于决策。
3. **接入合法走法，再接入 `Hard` 竞赛引擎。** 第一版调用 `generateLegalMoves` 选取合法行动验证联调通路，按 `x0=from.y, y0=from.x, x1=to.y, y1=to.x` 输出。裁判接受走子后，直接接入 **`makeBotzoneAiConfig()`（`Hard` 级竞赛配置）与 `chooseMove`**。必须启用严格单步时间预算控制与完整层回退保护：搜索前先保留合法备用步，预算耗尽时立即返回最近完整完成层的最佳行动。菜单、棋盘显示和调试文字均留在协议输出之外。
4. **独立构建与零文件依赖部署。** 使用第 5 节的 `einstein_botzone` 目标（启用 `-DEINSTEIN_BUILD_BOTZONE=ON`）。后续将 Botzone `Hard` 权重、缩放系数与布阵池编译为 C++ 常量，使参赛二进制**不依赖任何外部配置文件**即可在评测沙箱运行。提交前按平台公告核对允许的库、编译环境、时限和打包方式。

### 8.3 可复现的首步样例

双方都按 `region` 顺序放置 1～6，固定首回合骰子为 2。联调时给红方 Bot 输入下面一行。这是按 PDF 第 3 节构造的测试局面。

```json
{"phase":"move","color":0,"dice":2,"board":[[1,2,3,0,0],[4,5,0,0,0],[6,0,0,0,-6],[0,0,0,-5,-4],[0,0,-3,-2,-1]],"red_code":0,"blue_code":0,"opp_code":0,"lastx0":-1,"lasty0":-1,"lastx1":-1,"lasty1":-1}
```

其中一种合法响应如下。红 2 从第 0 行第 1 列移到第 1 行第 2 列。验收时允许 AI 选择红 2 的其他合法走法。

```json
{"x0":0,"y0":1,"x1":1,"y1":2}
```

### 8.4 本地裁判联调与验收

联调程序用 `{"log":[]}` 启动课程裁判，从返回的 `content["0"]`、`content["1"]` 取出请求，分别交给两个 Bot。将裁判输出包装为 `{"output":…}` 追加到日志，再把双方布局响应合并成同一个玩家日志帧。之后每轮取出行动方的请求，将该 Bot 的响应写入对应玩家的 `response` 字段，并把更新后的日志交回裁判。收到 `command="finish"` 时记录结果。保存裁判实际下发的骰子，便于重放失败回合。裁判构建命令见 [README](README.md#单独运行课程裁判)。

| 验收用例 | 通过条件 |
| --- | --- |
| 双方分别使用排列和编号布阵 | `code=0` 与升序排列得到相同棋盘，`code=719` 对应降序排列。重复编号或越界编号触发布局判负，双方布局均非法时 `display.winner=2` |
| 固定骰子覆盖红蓝双方 | 首步样例只移动红 2；蓝方样例朝左、上或左上移动。缺同号且骰子为 4、存活编号为 1、3、6 时，只能移动 3 或 6 |
| 单行响应与错误裁决 | 响应可单独解析成一个 JSON 对象。给裁判注入格式错误的走子响应或越界走法时，裁判判行动方负 |
| 两个 Bot 完成一盘 | 从同时布阵走到角点胜或清子胜，过程中无非法响应；终局记录胜者并停止请求。平台实战时另保存有效对局记录 |

## 9. 实现顺序与阶段完成条件

| 阶段 | 编写顺序 | 完成条件 | 当前进度 |
| --- | --- | --- | --- |
| 0 环境 | 工具安装 → 环境检查示例 → Git 与基础 CMake | 小程序能编译运行 | 已完成 |
| 1 核心 | 数据类型 → 布阵 → 选子 → 走法 → 吃子 → 胜负 | 指定局面测试全部通过 | **已完成**，含双方合法走法枚举 |
| 2 对局 | 阶段机 → 骰子 → 三档难度选择 → 输入解析 → 电脑回合回显 | 可选择 `Easy/Normal/Hard` 完整进行一盘人机对弈 | **已完成**，三档均可开局并连续对弈，具体棋力见阶段 4 |
| 3 恢复 | 存档格式 → 扩展 `DIFFICULTY` 字段 → 完整校验 → 暂停续局 | 已掷骰存档恢复后点数与难度不变，读档失败保留原局 | **已完成**，三档难度往返、坏档处理及已掷骰续局均有测试 |
| 4 策略 | 四项特征评估 → Easy Greedy → Normal 浅层搜索 → Hard 迭代加深与预算保护 → AI 布阵 | 三档决策合法、预算超限能安全回退、性能可测量 | **部分完成**，RandomLegal、四项特征评估与 Easy Greedy 已接通。Normal 和 Hard 暂用 RandomLegal，正式搜索和分档布阵待做 |
| 5 调优 | 自动对局 → 基准阶梯赛 → `Normal` 轻量调参与人机 55 开校准 → `Hard`（Botzone）精益求精调优与布阵筛选 | 强度梯度可复现，`Normal` 人机约 55 开，`Hard` 经独立终测验证 | 待实现，已有随机排列和命令行帮助 |
| 6 交付 | 文档 → 验收局面 → 干净环境编译 → 打包 | 助教按说明即可构建、运行和演示 | 进行中，已有构建说明与部分验收用例 |
| 7 参赛 | 按 PDF 和裁判接入 `Hard` 竞赛级引擎与布阵池 → 样例与平台实战迭代 | 两阶段输出通过裁判，并在 Botzone 实战复盘持续优化 | 已接通双方布阵、Hard 走子及本地整盘联调。优势布阵池筛选与平台参赛待做 |

第 7 阶段可在棋规核心完成后与后期本地工作穿插进行。核心功能未完成时，不让 GUI、复盘或复杂训练占用主要开发时间。报告从第 1 阶段开始记录设计理由和测试结果，避免最后凭记忆补写。

## 10. 测试与验收清单

**本地人员侧已实现**：六项菜单、选色与红方先手、手动、顺序及随机布阵、棋盘显示、掷骰与合法选子、起终点输入与重试、移动与双方吃子、角点胜与清子胜、换方、暂停、保存及读取。继续对局可恢复到选子或输入坐标的位置。第 3.6 节列出对应测试。

- **人员布阵已完成。** 新局支持手动输入、`default` 和 `random`。随机布阵只洗牌一次，按所选阵营落位。暂停后继续或重新启动程序读档均保留原棋盘。
- **自选难度与完整人机回合已接通。** 人员可执任一方。电脑自动掷骰或沿用读档点数，选步后回显棋子、坐标和吃子结果，更新棋盘，继续下一回合或显示胜者。Easy 使用 Greedy，Normal 和 Hard 暂用随机合法走法。
- PDF 第 3 节的布阵和走子协议已接入。课程裁判已接受双方布阵和 Hard AI 走子；固定骰子选子、非法响应判罚和整盘自对弈都有可重复运行的[本地联调命令](adapters/botzone/README.md#用课程裁判跑整盘)。

当前 Debug 与 Release 构建下的 6 项 CTest 均已通过。下表列出整个项目的验收目标。功能是否已接入见上文，表中的场景也用于后续回归。

| 分类 | 必测场景 | 预期结果 |
| --- | --- | --- |
| 初始布局 | 自动布局多次生成；手动编号重复或缺失 | 正确布局始终为三角形；错误输入被拒绝 |
| 难度选择 | 开局选 `1 (Easy)`、`2 (Normal)`、回车默认、`3 (Hard)`；非法输入；中途 `menu` 返回；电脑回合界面 | 正常写入对应难度，回车默认 `Normal`，非法重试、`menu` 不破坏原对局；电脑回合回显点数、棋子、起终点、吃子与棋盘 |
| 选子 | 同号存在；上下候选都存在；仅一侧存在 | 同号必选，否则分别取下侧最大与上侧最小编号 |
| 具体编号 | 骰子 4，剩余 `1,3,6`；骰子 4，剩余 `1,2` | 前者候选 `3,6`；后者仅 `2` |
| 移动 | 每个方向、边界、走两格、后退、起点为空 | 合法动作执行；其余拒绝且状态不变 |
| 吃子 | 吃敌方、吃己方 | 落点原棋子均被移除 |
| 胜负 | 到对方角点；仅进入对方非角点出发格；吃掉最后一枚敌子 | 第一、第三种结束；第二种不因进入区域而获胜 |
| 先手 | 人员分别执红、执蓝开新局 | 两盘均由红方先行，分别由人员、AI 行动 |
| 回合 | 非法输入后重试；返回菜单后继续 | 骰子、行动方与当前难度保持不变 |
| 存档 | 未掷骰保存；已掷骰未走棋保存；AI 行动前保存；覆盖三档难度 | 恢复正确阶段与对应难度，不重掷已有骰子 |
| 坏存档 | 缺失、截断、重复编号、错误阶段、未知版本、缺失或非法 `DIFFICULTY` | 提示错误，不覆盖原对局 |
| AI | 三档（`Easy/Normal/Hard`）在多种局面和点数；立即可胜；预算耗尽；同分打破 | 输出始终合法，优先立即胜利，预算不足返回最近完整层备用行动 |
| 训练 | 基准阶梯赛；同配置复现；检查 `test.txt` 不参与调参；`Hard` 耗时分布 | 满足 `RandomLegal < Easy < Normal < Hard` 强度梯度，记录可核对，`Hard` 稳定满足 Botzone 时限 |
| Botzone | 第 8 节的 `Hard` 布阵、首步、非法响应和整盘联调 | 两个阶段的输出均能被课程裁判解析，零外部文件依赖完成合法对局至终局 |
| 构建 | 新目录配置、Debug 与 Release 测试 | 不依赖开发者机器上的临时文件 |

边界测试使用固定骰子替身，避免靠运气触发情形。再进行批量完整自动对局，检查每步行动来自合法集合、棋子数不会增加、游戏结束后没有额外行动。按第 7.2 节的 `< 80` 步理论总步数上界，模拟器防御性步数上限设为 **100 步**；若实际对局触发该上限，应记录为程序异常并排查，不能擅自当成课程规则中的和棋。

## 11. 提交材料与报告安排

按作业要求准备源码及完整项目、编译运行说明和实验报告；同时准备目标环境可运行的可执行文件。报告建议使用 Markdown，必要时另导出 PDF。两人合作时在源码中按函数注明主要完成人，在报告中说明共同部分各自承担的工作，每个人都应能解释整体流程。

报告按以下内容组织：规则依据与产品功能；数据结构和状态机；选子、移动、吃子和胜负；AI 评分与搜索；训练与对比结果；存档格式和恢复；测试、已知问题与个人分工。没有实际运行的数据不能写成实验结果，Botzone 适配进度以实际通过的裁判测试为准。

Word 文件规定材料截止日期为 **2027 年 1 月 1 日，具体截止时刻以课程通知为准**；还需在公布的期限内完成验收。未按要求参加指定 Botzone 比赛的作品，原则上最高评为 8.5 分。参赛不代替本地验收与个人答辩，参赛有效条件和截止时间等待课程通知。

本地人机对局、存档恢复和 Easy Greedy 里程碑已完成。按第 6.3 节，下一项策略工作是实现 Normal 的 Depth 2 Expectiminimax，并用固定局面验证对手应手与六面骰的期望值。
