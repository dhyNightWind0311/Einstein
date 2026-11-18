# 爱因斯坦棋 Linux 开发与实现规划

本文用于指导 C++ 课程大作业的后续实现，覆盖 Linux 开发环境、CMake 构建、目录组织、棋规与对局流程、存档、AI 搜索与训练、测试和 Botzone 接口预留。

**课程棋规共同依据 [rules.docx](rules.docx) 和 [einstein.pdf](einstein.pdf)（2026 年 11 月 18 日版，第 1.1 节）。** 本地对弈、AI、训练和规则测试共用下述棋规。Botzone 的坐标、消息和裁决另见 PDF 第 3 节及 [judger.cpp](judger.cpp)。本文中的架构、工具版本、训练规模、评分权重和阶段安排均为实施建议，不是课程新增要求。

当前仓库已有可编译的开发骨架。本地入口已接通选色、顺序布阵、首回合掷骰和人员或 AI 选子，Botzone 入口可回复布阵请求，训练工具可显示帮助。第 3.4 节逐项标记现有接口及待开发方法，第 9 节给出各阶段完成条件。

## 1. 产品范围与固定棋规

### 1.1 第一版产品

完成一款终端中的单盘人机对弈程序，使用 C++17，实现新局、继续、保存、读取、操作说明和退出。清楚显示棋盘、坐标、人员方与 AI 方阵营、先手、当前行动方、骰子点数和本回合可选棋子。

第一版采用标准库和字符界面。后续增加难度选择、走棋记录、复盘和 AI 策略比较。Botzone 使用独立入口，与本地程序共用棋规和 AI。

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

从包含 `CMakeLists.txt` 的项目根目录执行。当前 CLI 先选色，再显示初始棋盘、行动方、点数和候选编号，完成首回合选子后退出。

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
│   ├── arena_main.cpp           AI 对战评估入口，第二阶段
│   └── tune_main.cpp            自动参数调优入口，第二阶段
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
│   ├── ai_tests.cpp
│   └── fixtures/botzone_layout.json  红方布阵请求，后续在此补局面与坏存档
├── configs/
│   ├── ai_default.txt           默认权重与搜索配置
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
| `Position` | `x, y` | 内部范围 0～4 |
| `Piece` | `color, number` | 编号 1～6 |
| `Board` | `5×5 optional<Piece>` | 空格无棋子，格子是位置的唯一事实来源 |
| `Move` | `from, to` | 不重复保存可从棋盘推导的棋子编号 |
| `GameState` | 棋盘、当前行动方、行动阶段、可选骰子、可选胜者 | 不包含终端和文件流 |
| `Session` | 可选 `GameState`、人员方阵营 | 无对局时状态为空；AI 方由人员方推出 |
| `SearchBudget` | 深度、节点上限、可选时间预算 | 时间使用单调时钟计算 |
| `AiConfig` | 策略、权重、预算、可选随机种子 | 默认值内置，外部参数文件可覆盖 |

第一版扫描 25 个格子获取剩余棋子即可，无需维护另一份容易失去同步的位置表。存档中保存课程棋规版本标识（建议 `course_v1`），读取时校验兼容性。

### 3.4 逐文件开发清单

公共类型和函数声明放在 `include/einstein/`，调用方用 `#include "einstein/模块名.h"` 引入接口，实现放在对应的 `.cpp`。Botzone 私有接口随适配器放置。下表“已有”列对应当前能编译的代码，“下一步”列给出拟新增的接口及调用责任。

| 文件（头文件 → 实现） | 已有 | 下一步要实现的方法、输入输出和调用方 |
| --- | --- | --- |
| `types.h` | `Color`、`Phase`、`Position`、`Piece`、`Move`、`Layout`、`Board`、`GameState`、`Session` | 各模块传递这些值类型；需要比较走法时给位置和行动增加值相等判断。棋盘是格子占用的唯一来源。正式存档和协议适配都转换到同一个模型。 |
| `rules.h` → `src/core/rules.cpp` | `initializeBoard(red, blue)` 校验两组排列，成功返回棋盘，非法排列返回空值。`getSelectablePieces(board, color, dice)` 返回本方同号或上下两侧最近的候选编号 | 让 `validateMove` 和 `generateLegalMoves` 共用选子与位移判断。`applyMove` 校验后在副本移动，记录落点原棋子，调用 `checkWinner`，返回后继状态及吃子信息或错误。控制器、搜索、模拟器均使用同一后继状态逻辑。 |
| `dice.h` → `src/app/dice.cpp` | `int rollDice(std::mt19937& engine)` 从调用方提供的引擎均匀取 1～6；当前引擎由 CLI 创建，控制器通过回调取点 | 接入回合循环时复用对局引擎，策略随机性使用独立引擎。 |
| `game_controller.h` → `src/app/game_controller.cpp` | `startNewGame(session, human, red, blue)` 成功才替换会话；红方从 `NeedRoll` 开始。`rollIfNeeded(session, nextRoll)` 保存有效点数并进入 `NeedMove`，重复调用返回原点数 | 新增 `submitHumanMove(session, move)` 和 `playAiTurn(session, config)`。检查人员/AI 身份和阶段；取得点数后进入 `NeedMove`。人员和 AI 的走法都交给 `applyMove`，成功时把后继状态写回会话。读档使用临时会话替换，恢复到原阶段。 |
| `console_ui.h` → `src/ui/console_ui.cpp`；`apps/cli_main.cpp` | `promptHumanColor` 读取阵营；`renderBoard`、`showTurn` 显示棋盘与行动方。CLI 显示点数和候选，人员用 `promptPieceNumber` 选编号，AI 取首个候选 | `main` 装配会话、引擎和策略；`runConsole(in, out, …)` 管理菜单循环，`parseMove(line)` 严格解析四个 1～5 的坐标，再减一转为 `Move`。UI 调控制器取得结果，显示骰子、候选编号、吃子和胜者；EOF 正常退出。 |
| `storage.h` → `src/io/storage.cpp` | `readSaveHeader(in)` 读取一行并核验 `EINSTEIN 1 course_v1` | 写 `saveSession(path, session)`、`loadSession(path)` 和内部 `validateSession`。头信息后依次记录人员颜色、行动方、阶段、骰子、胜者和棋盘。返回已验证的临时会话或具体错误；控制器只在成功时替换当前会话。按第 4.4 节处理截断文件与写入失败。 |
| `evaluation.h` → `src/ai/evaluation.cpp` | `distanceToGoal(position, color)` 返回到目标角的切比雪夫距离 | 写 `extractFeatures(state, perspective)` 与 `evaluate(state, perspective, weights)`。先处理终局，再计算第 6.2 节的五项特征；即时胜率用规则模块枚举。评分由贪心、搜索和调参共用。 |
| `ai.h` → `src/ai/ai.cpp` | `chooseRandomMove(legalMoves, engine)` 能从非空走法表均匀取一个行动 | 定义 `SearchBudget`、`AiConfig`、搜索统计；`chooseMove(state, config, engine)` 调用走法生成器，按策略调随机选步、贪心或概率搜索。仅在状态副本中试走；返回可选行动及统计。外部参数由 `loadAiConfig` 校验，缺失或非法时可回退内置值。 |
| `simulation.h` → `src/training/simulation.cpp` | `sampleLayout(layoutEngine)` 生成合法排列 | `playGame(scenario, redAI, blueAI)` 根据场景初始化，用模拟器私有的骰子逐步调用 `chooseMove`、`applyMove`，输出胜者、走子记录和资源统计。`runPairedMatches` 在相同布局和骰序列上交换策略执色，汇总两盘指标。 |
| `apps/arena_main.cpp`、`apps/tune_main.cpp` | 两个入口均提供 `--help` | Arena 的 `main` 解析第 7.5 节参数，读取配置、调用 `runPairedMatches`、导出 CSV。Tune 的 `main` 生成候选权重，分别在训练和验证场景上调用同一个模拟库，并把入选配置写入独立文件。工具之间通过库函数共享逻辑。 |
| `adapters/botzone/main.cpp`、`protocol.h`、`protocol.cpp` | `main` 将三个标准流交给 `handleRequest`，后者解析一行布局请求并返回顺序排列 | 在 `protocol.cpp` 完善布局字段校验，增加 `decodeMoveRequest` 和 `encodeMove`；将完整棋盘、`color`、`dice` 转成 `NeedMove` 状态，交给 `chooseMove`，再把行动转回行列。协议错误走诊断流，标准输出留给 JSON。按第 8 节使用独立裁判验证。 |

### 3.5 调用顺序与状态所有权

- **新局。** `cli_main → startNewGame → initializeBoard`。控制器取得合法棋盘后拥有活动会话，UI 从只读棋盘绘制，人员选蓝时仍由红方 AI 先行。
- **掷骰与选子（已接通首回合）。** `cli_main → rollIfNeeded → nextRoll → rollDice`。CLI 把棋盘、行动方与已掷点数传给 `getSelectablePieces`。人员输入无效编号时，`promptPieceNumber` 复用同一候选列表，AI 从同一规则产生的列表取首项。
- **人员移动（待实现）。** 显示候选后走 `parseMove → submitHumanMove → applyMove → validateMove / checkWinner`。失败时返回错误给 UI，仍等待同一方使用原骰子重试。合法非终局后继由规则层切换行动方、清空骰子；控制器直接接收结果，避免切换两次。
- **AI 和训练（待实现）。** 本地由 `playAiTurn`、训练由 `playGame`、Botzone 由 `handleRequest` 准备带点数的状态，三者均调用 `chooseMove`。它先向 `generateLegalMoves` 取得候选；随机策略调用 `chooseRandomMove`，贪心和搜索在副本上试走并调用 `evaluate`。本地和模拟器提交真实走法；Bot 输出一行坐标，由裁判推进平台棋盘。
- **保存与继续（待实现）。** 菜单发出保存或读取操作，控制器调用存档层。恢复 `NeedMove` 直接显示原骰子及可选子；恢复 `NeedRoll` 才开始新一次取点，`Finished` 展示结果。返回菜单和继续只改变 UI 显示状态。

### 3.6 测试、配置与记录文件

| 路径 | 当前用途及后续写入内容 |
| --- | --- |
| `tests/env_check.cpp`、`tests/rules_tests.cpp` | 前者单独检查 C++17 标准库；后者逐格核对初始布局、非法排列、同号、两侧与单侧候选、空阵营及非法骰值。接着加入边界移动、自吃、角点胜和清子胜局面。 |
| `tests/controller_tests.cpp`、`tests/storage_tests.cpp` | 前者检查新局身份与阶段、失败保留旧会话和骰值范围，并通过回调计数验证同回合只掷一次、空会话及终局不掷骰。后者校验存档头及读流位置，后续用临时目录执行保存→恢复和坏档保留原局测试。 |
| `tests/ai_tests.cpp`、`tests/fixtures/` | 当前测试目标角距离和空/单走法输入。后续用指定局面检查 AI 总选合法步、立即获胜和超预算备用步。现有 `botzone_layout.json` 可直接喂给 Bot；补充第 8 节的走子样例和异常存档。 |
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
| `generateLegalMoves` | 棋盘、行动方、骰子 → 行动集合 | 按候选棋子枚举三方向并过滤越界 |
| `validateMove` | 状态、行动 → 成功或具体错误 | 与生成合法走法的规则一致 |
| `applyMove` | 状态、合法行动 → 新状态与吃子信息 | 允许吃己方；失败不修改状态 |
| `checkWinner` | 移动后棋盘、刚行动方 → 可选胜者 | 到达角点或对方无子立即结束 |
| `chooseMove` | 只读状态、AI 配置 → 可选行动与统计 | 使用已经生成的骰子，不修改真实状态 |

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

建议使用 `std::getline` 读取整行，再进行严格解析；拒绝缺少参数、多余参数、非数字、超范围等输入。遇到输入结束应正常退出或回到可控状态，不进入无限错误循环。

每次显示棋盘时附上当前阵营、人员/AI 身份、骰子和候选编号。错误提示应具体，例如“该棋子不在本回合可选范围”或“红方只能向右、下、右下移动一格”。

### 4.4 存档和恢复

建议使用带版本号的文本格式，内容包括格式版本、规则标识、25 格棋盘、当前行动方、人员与 AI 阵营、行动阶段、骰子和游戏结果。AI 配置可作为扩展保存。

读取必须分三步：读入临时对象、完整校验、成功后替换当前对局。检查棋子编号范围、同阵营编号唯一、阵营合法、双方身份互补、阶段与骰子一致，以及棋盘与终局标记一致。非终局不能出现一方已经无子或已达获胜角点的矛盾状态。

解析失败、文件不存在、不支持的版本和非法内容均应返回可读错误。保存时检查写入和关闭是否成功；可先写入同目录临时文件，再在成功后替换目标文件，降低中途写坏已有存档的风险。

课程要求恢复当前骰子，不要求恢复未来骰子序列。若扩展支持完全复现未来随机过程，应另行序列化完整随机引擎状态，不能仅保存一个最初种子就宣称实现了中途续接。

## 5. CMake 构建与模块链接

可执行构建定义在根目录 [CMakeLists.txt](CMakeLists.txt)。新增实现文件要加入所属目标，调用方包含公共头文件并链接库。编译选项由 `einstein_options` 统一传递。

| 目标 | 链接依赖 | 可验证的入口 |
| --- | --- | --- |
| `einstein_core`、`einstein_ai` | core 提供公共头文件；AI 链接 core | 规则测试与 AI 测试 |
| `einstein_app`、`einstein_cli` | app 链接 core 和 AI；CLI 通过 app 使用新局控制与规则 | `./build/debug/einstein_cli` 显示顺序布阵 |
| `env_check`、四个模块测试程序 | CTest 注册环境、规则、控制、存档、AI 五项测试 | 按第 2.4 节构建并运行 CTest |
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

### 6.1 哪些需要训练

| 方案 | 是否必须训练 | 项目定位 |
| --- | --- | --- |
| 随机合法走法 | 否 | 检查程序流程、提供最低基线 |
| 手工评分与贪心 | 否 | 第一版可解释 AI |
| 考虑骰子的搜索 | 否，但评分可调优 | 建议作为正式版本主体 |
| 评分权重自动调优 | 需要自动对局评估 | 推荐的训练路线 |
| 学习型价值模型 | 需要数据与训练 | 有余力时的研究扩展 |

课程并未要求神经网络。建议首先完成“评分函数 + 含骰子概率的搜索”，再用自动对局调节权重；通常不需要 GPU。搜索深度与训练规模最终按实际机器测量决定。

### 6.2 基线与评分函数

先实现 `RandomLegal`：从合法行动中均匀随机选择，作为测试对手。再实现 `Greedy`：模拟所有合法行动，立即获胜的行动优先，否则选择局面评分最高者。

建议使用以下从某个固定评价方出发的特征：

| 特征 | 定义建议 | 说明 |
| --- | --- | --- |
| 最快棋子的进度差 | 对手最短剩余距离减去己方最短剩余距离，再除以 4 | 到目标角的几何距离为 `max(abs(dx), abs(dy))`，不是实际获胜所需回合 |
| 平均进度差 | 己方平均进度减去对方平均进度 | 表示整体推进情况 |
| 子力差 | `(己方棋子数 - 对方棋子数) / 6` | 只能作为一个特征，棋子多不一定更好 |
| 一步获胜机会差 | 己方下一回合可立即获胜概率减去对手对应概率 | 分别枚举六个骰子及其合法行动 |
| 行动方信息 | 己方即将行动为 1，对手即将行动为 -1 | 区分相同棋盘在不同回合的价值 |

对“下一回合可立即获胜概率”，将每个骰子下存在至少一个获胜走法计为成功，再除以 6。双方各自计算是静态特征，不意味着双方都会在当前局面连续行动而棋盘不变。

将各特征缩放到近似 `[-1,1]`，用加权和经过 `tanh` 得到非终局评分。终局直接返回胜 `+1`、负 `-1`，不再用普通特征评分。前四项初始权重可试 `0.40、0.15、0.10、0.35`，行动方权重先设为 0；这些仅为待验证起点。

吃己方棋子可能改善编号选择机会，因此不应写死为禁止行为。搜索会根据后续局面判断是否值得这样走。

### 6.3 含骰子概率的搜索

使用带机会节点的极大极小搜索，可称为 Expectiminimax：己方决策取最大值，对手决策取最小值，尚未掷出的骰子取六种点数的均值。随机事件用概率加权求期望是此类搜索的核心思想。[Berkeley CS188 关于机会节点的说明](https://inst.eecs.berkeley.edu/~cs188/textbook/games/expectimax.html)

统一从根节点 AI 的视角评价，搜索深度按“实际走了几步棋”计数，掷骰不扣深度。以下是本项目的伪代码：

```text
value(state, remaining_moves, root_color):
    if state 已结束:
        return root_color 获胜 ? +1 : -1
    if remaining_moves == 0:
        return evaluate(state, root_color)

    if state.phase == NeedRoll:
        return 六个 value(state 设置对应骰子并进入 NeedMove,
                         remaining_moves, root_color) 的平均值

    values = []
    for move in generateLegalMoves(state):
        next = 在副本上执行移动、检查胜负，未结束才切换行动方
        values 加入 value(next, remaining_moves - 1, root_color)

    return 当前行动方为 root_color ? max(values) : min(values)
```

根节点已经知道本回合点数，直接枚举该点数下的合法走法；只对未来未知骰子展开概率分支。不能提前读取模拟器实际准备使用的未来骰子序列。

从 2～3 步深度开始评估，再考虑迭代加深、局面缓存和节点预算。每次决策先保留一个合法备用行动，只采用完整完成的一层搜索结果；预算耗尽时返回最近完整结果。普通极大极小的剪枝规则不能未经修改直接套用到机会节点。

缓存键至少包括棋盘、行动方、骰子状态、搜索深度；若不同根评价方或权重版本共享缓存，也要包含它们或在每次决策时清空缓存。

## 7. AI 如何训练与验证

### 7.1 推荐路线为自动调参

建立无界面的 C++ 自动对局器 `einstein_arena`，使用正式棋规进行 AI 对 AI 对局。参数调优器 `einstein_tune` 修改评分权重，再调用自动对局器比较效果。训练工具也用 C++ 实现，保持项目语言和部署方式统一。

训练前必须先通过规则与存档测试；否则训练可能只是在利用程序错误。

### 7.2 自动对局器需要记录什么

每盘记录规则版本、双方策略与权重版本、布局种子、骰子种子、策略随机种子、先手、胜者、每步骰子和行动、搜索节点数及耗时。汇总记录胜率、非法行动数、超预算次数、平均和高分位决策耗时。

布局随机、骰子随机、策略探索随机使用独立随机引擎。保存实际生成的布局和骰子序列，避免跨编译器的随机分布实现差异影响复现。

每个实验场景配对运行两盘。两盘均由红方先手，使用相同布局和按行动步索引的骰子序列，第二盘交换两种策略执掌的颜色，使每种策略各执先一次。预生成序列只能由模拟器读取，不能传给 AI。

对手池至少包含随机基线、手工贪心、旧版最佳搜索策略。不能仅通过击败随机策略就认定新版本更强。

### 7.3 一次完整调参流程

1. 固定规则、特征定义、搜索深度和节点预算，保存手工基线权重。
2. 预先划分训练、验证和最终测试场景，三者使用互不重叠的布局与随机种子配置。
3. 从当前权重产生候选：每次选择一个或几个权重加上小扰动，例如 `±0.05`、`±0.10`；适当限制数值范围。
4. 在相同训练场景上比较候选和当前最佳，对固定对手池计算平均表现；非法行动为零是基本条件。
5. 有稳定改善才更新当前最佳；多轮无改善时缩小扰动幅度，也可从不同初值重启。
6. 定期使用验证集检查候选，按验证表现选择版本；最终测试集只在版本冻结后使用。
7. 输出参数文件、实验配置、代码版本和结果表。新权重未通过验证时继续使用旧版本。

小规模调参可从每个候选约 200 盘配对对局开始，候选多时先粗筛；入围版本用约 1,000 盘验证，最终版本用约 2,000 盘独立评估。这些是预算起点，不是有效性的保证，实际数量应结合耗时和结果波动调整。

训练和验证若反复使用同一批场景会产生适应偏差，因此最终测试场景要保留。小幅胜率变化需要检查不确定性：建议以“配对场景”为单位重复抽样，给出胜率差的区间，或使用多批独立场景验证，不能把相关的两盘当成完全独立样本夸大证据。

### 7.4 学习型价值函数作为可选扩展

如果希望增加真正的数据驱动模型，可先训练一个小型价值函数，不必直接做复杂神经网络或完整强化学习系统。

建议流程：用已完成的搜索策略与混合对手产生完整对局，采集局面特征及最终结果；从固定红方视角标记胜为 `+1`、负为 `-1`，并将当前行动方作为特征。模型使用 `v = tanh(w·x + b)`，最小化 `(v-z)^2`，通过梯度下降更新 `w` 和 `b`。

按“整盘对局”划分数据，不能将同一盘的相邻局面拆到训练集和测试集。对大量相似局面进行抽样，避免一盘特别长的棋占据过多训练权重。终局结果监督得到的是数据中对战策略下的结果估计，不保证等于最优对抗价值。

将训练好的模型放入原搜索器的叶节点评分位置，在相同预算下与手工评分比较。模型视角为红方时，蓝方搜索要取相反数。参数文件写入特征版本和规则版本；加载失败时使用内置默认参数。

后续可以迭代“生成新对局 → 训练新模型 → 对抗评估”，并保留旧模型作为对手池成员。模型更复杂或训练轮数更多不等于棋力必然提高，升级依据仍是未参与训练的对抗评估。

### 7.5 计划中的训练命令

以下是待实现的命令接口示例。`games` 指总盘数，配对评估要求其为偶数；实验配置应记录具体对手池和互不重叠的场景划分。

```bash
cmake -S . -B build/train -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DEINSTEIN_BUILD_TRAINING=ON
cmake --build build/train --parallel 2

# 在固定场景上建立基线
./build/train/einstein_arena \
  --candidate configs/ai_default.txt \
  --suite configs/experiments/validation.txt \
  --games 1000 \
  --output data/metrics/baseline.csv

# 调参；输出路径与默认参数分开，验证后再决定是否替换
./build/train/einstein_tune \
  --initial configs/ai_default.txt \
  --train-suite configs/experiments/train.txt \
  --validation-suite configs/experiments/validation.txt \
  --output configs/ai_candidate.txt
```

第一版默认参数内置于程序，以便助教无需训练即可运行。训练结果与运行程序解耦；Botzone 如限制读取文件，未来可将最终参数作为 C++ 常量编译进去。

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

1. **接通布阵。** 在 `adapters/botzone/main.cpp` 读取一行请求，按 `phase` 分派，向标准输出写一行紧凑 JSON。将 JSON 解析、校验和序列化放进 `protocol.cpp`。第一版可固定回答 `{"layout":[1,2,3,4,5,6]}`，第一个数字对应请求中的 `region[0]`。红蓝双方都按收到的顺序放子。这一响应与 `{"code":0}` 等价。
2. **把走子请求转换为局面。** 从 `board[r][c]` 读取 5×5 个整数，按符号还原阵营、按绝对值还原编号，内部位置取 `Position{x=c, y=r}`。用请求的 `color` 和 `dice` 建立 `NeedMove` 状态。`red_code`、`blue_code` 是双方的初始布局编号，`opp_code` 是对手的编号。`lastx0,lasty0,lastx1,lasty1` 描述对手上一步，红方第一步收到的四个值均为 `-1`。当前棋盘已包含上一步的结果，可直接用于决策。
3. **接入合法走法，再接 AI。** 第一版调用 `generateLegalMoves`，选取一个合法行动，按 `x0=from.y, y0=from.x, x1=to.y, y1=to.x` 输出。裁判接受走子后，再接入共用的 `chooseMove`。搜索耗尽预算时，返回本回合事先保留的合法行动。菜单、棋盘显示和调试文字均留在协议输出之外。
4. **独立构建参赛程序。** 使用第 5 节的 `einstein_botzone` 目标。JsonCpp 在 Botzone 开关内查找并链接。日常构建默认关闭此目标；开发适配器时启用 `-DEINSTEIN_BUILD_BOTZONE=ON`。提交前按平台公告核对允许的库、编译环境、时限和打包方式。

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

| 阶段 | 编写顺序 | 完成条件 |
| --- | --- | --- |
| 0 环境 | 工具安装 → 环境检查示例 → Git 与基础 CMake | 小程序能编译运行 |
| 1 核心 | 数据类型 → 布阵 → 选子 → 走法 → 吃子 → 胜负 | 指定局面测试全部通过 |
| 2 对局 | 阶段机 → 骰子 → 输入解析 → 棋盘与菜单 → 随机合法 AI | 可完整进行一盘人机对弈 |
| 3 恢复 | 存档格式 → 完整校验 → 读写错误处理 → 暂停续局 | 已掷骰存档恢复后点数不变，读档失败保留原局 |
| 4 策略 | 贪心评分 → 概率搜索 → 节点预算与合法备用行动 | 决策合法，搜索结果可解释，性能可测量 |
| 5 调优 | 自动对局 → 数据记录 → 参数搜索 → 独立评估 | 有可复现的基线与对比结果 |
| 6 交付 | 文档 → 验收局面 → 干净环境编译 → 打包 | 助教按说明即可构建、运行和演示 |
| 7 参赛 | 按 PDF 和裁判实现适配器 → 样例与实战验证 | 两个阶段响应通过裁判，并完成平台验证 |

第 7 阶段可在棋规核心完成后与后期本地工作穿插进行。核心功能未完成时，不让 GUI、复盘或复杂训练占用主要开发时间。报告从第 1 阶段开始记录设计理由和测试结果，避免最后凭记忆补写。

## 10. 测试与验收清单

**当前核对范围（截至首回合选子）。** Word 第一部分第 2～4 项与 PDF 第 1.1 节中的棋盘、坐标、双角三角布阵、阵营、红方先手、六面骰和编号选择已在当前实现中核对。选子错误后重试沿用同一骰子。完整作业还有以下验收缺口：

- PDF 第 2.1 节要求能够选择布阵编号。底层接受合法排列，本地入口固定传入两份 `orderedLayout`；需把人员输入的排列和计算机选定的排列接入新局。训练模块中的随机排列目前仅是独立函数。
- Word 第一部分第 1、5～8 项要求菜单、起终点输入、移动与吃子、AI 选目标格、胜负、回合切换和可恢复的存档。目前选编号后程序结束。存档头解析和 AI 基础函数已具备；暂停、返回菜单、读档后的骰子保持仍需端到端验证。
- PDF 第 3 节的合法布局响应已由课程裁判接收。适配器目前只按 `phase` 分派，规划中的 `color`、`region` 字段校验和走子响应尚待实现。

下表列出整个项目的验收目标。

| 分类 | 必测场景 | 预期结果 |
| --- | --- | --- |
| 初始布局 | 自动布局多次生成；手动编号重复或缺失 | 正确布局始终为三角形；错误输入被拒绝 |
| 选子 | 同号存在；上下候选都存在；仅一侧存在 | 同号必选，否则分别取下侧最大与上侧最小编号 |
| 具体编号 | 骰子 4，剩余 `1,3,6`；骰子 4，剩余 `1,2` | 前者候选 `3,6`；后者仅 `2` |
| 移动 | 每个方向、边界、走两格、后退、起点为空 | 合法动作执行；其余拒绝且状态不变 |
| 吃子 | 吃敌方、吃己方 | 落点原棋子均被移除 |
| 胜负 | 到对方角点；仅进入对方非角点出发格；吃掉最后一枚敌子 | 第一、第三种结束；第二种不因进入区域而获胜 |
| 先手 | 人员分别执红、执蓝开新局 | 两盘均由红方先行，分别由人员、AI 行动 |
| 回合 | 非法输入后重试；返回菜单后继续 | 骰子与行动方保持不变 |
| 存档 | 未掷骰保存；已掷骰未走棋保存；AI 行动前保存 | 恢复正确阶段，不重掷已有骰子 |
| 坏存档 | 缺失、截断、重复编号、错误阶段、未知版本 | 提示错误，不覆盖原对局 |
| AI | 多种局面和点数；立即可胜；预算耗尽 | 输出始终合法，优先处理立即胜利，预算不足可返回合法备用行动 |
| 训练 | 同配置复现；检查最终测试场景不参与调参 | 记录可核对，无场景泄漏 |
| Botzone | 第 8 节的布阵、首步、非法响应和整盘联调 | 两个阶段的输出均能被课程裁判解析，合法对局走到终局 |
| 构建 | 新目录配置、Debug 与 Release 测试 | 不依赖开发者机器上的临时文件 |

边界测试使用固定骰子替身，避免靠运气触发情形。再进行批量完整自动对局，检查每步行动来自合法集合、棋子数不会增加、游戏结束后没有额外行动。若触发防御性步数上限，应记录为程序异常并排查，不能擅自当成课程规则中的和棋。

## 11. 提交材料与报告安排

按作业要求准备源码及完整项目、编译运行说明和实验报告；同时准备目标环境可运行的可执行文件。报告建议使用 Markdown，必要时另导出 PDF。两人合作时在源码中按函数注明主要完成人，在报告中说明共同部分各自承担的工作，每个人都应能解释整体流程。

报告按以下内容组织：规则依据与产品功能；数据结构和状态机；选子、移动、吃子和胜负；AI 评分与搜索；训练与对比结果；存档格式和恢复；测试、已知问题与个人分工。没有实际运行的数据不能写成实验结果，Botzone 适配进度以实际通过的裁判测试为准。

Word 文件规定材料截止日期为 **2027 年 1 月 1 日，具体截止时刻以课程通知为准**；还需在公布的期限内完成验收。未按要求参加指定 Botzone 比赛的作品，原则上最高评为 8.5 分。参赛不代替本地验收与个人答辩，参赛有效条件和截止时间等待课程通知。

本规划的首个可交付里程碑是：在 Linux 终端中显示合法初始棋盘，输入一步行动后完成合法性检查、吃子、胜负判断和正确换回合。随后按阶段补齐存档与 AI，最终形成可独立编译、可演示、可解释的完整项目。
