# Botzone 接入、联调与参赛完整开发指南

本文依据课程要求（[rules.docx](../rules.docx)、[einstein.pdf](../einstein.pdf) 第 2.3 节与第 3 节）、课程专用裁判源码（[judger.cpp](../judger.cpp)）及项目现有代码（[CMakeLists.txt](../CMakeLists.txt)、[adapters/botzone/](../adapters/botzone/README.md)、[ai.h](../include/einstein/ai.h)），整理从本地协议补全、裁判联调到 Botzone 平台提交与实战复盘的完整可执行流程。

---

## 一、课程要求核对与当前进度

### 1.1 课程硬性要求（直接影响评分）
1. **分数上限约束**（[rules.docx](../rules.docx) 三、6）：未按要求参加指定 Botzone 爱因斯坦棋比赛的作品，原则上**最高评为 8.5 分**；参赛不替代本地程序验收与个人答辩。
2. **规则必须完全对齐课程专用评测机**（[einstein.pdf](../einstein.pdf) 第 2.3 节）：
   - 起始三角区、目标角（红 `[4,4]`、蓝 `[0,0]`）、吃子（含自吃）、骰子规则（同号必选，缺号取上下最近）均以第 1.1 节和 [judger.cpp](../judger.cpp) 为准，不得套用其他平台或往年规则。
3. **交付材料**（[rules.docx](../rules.docx) 三、3 & 三、6）：
   - 除本地源码、编译运行说明与实验报告外，还须提交**Botzone 参赛代码、Bot 信息及符合课程要求的有效对局记录**。

### 1.2 当前代码状态
- **阶段 1 已接通**。Bot 能校验双方布阵请求，将走子请求解码为棋局，调用 Hard AI，并按裁判坐标输出合法走法。见 [协议入口](../adapters/botzone/protocol.cpp) 与 [AI 实现](../src/ai/ai.cpp)。
- **阶段 2 已验收**。独立 Release 构建可以编译 Bot、裁判和协议测试。五份单行请求样例已通过实际 Bot 入口，完整 CTest 共七项通过。见[协议测试](../tests/botzone_tests.cpp)和[样例目录](../tests/fixtures/)。
- **阶段 3 已通过本地验收**。固定裁判用例已接入 CTest，Release 配置下 8 项全部通过。50 盘自对弈均正常完赛并成功重放。阶段 4 为平台打包与参赛验证。

---

## 二、协议规范与坐标换算速查（对照 `einstein.pdf` §3 与 `judger.cpp`）

### 2.1 两阶段 JSON 协议

| 阶段 | 裁判发给 Bot 的请求字段 | Bot 必须返回的单行 JSON | 判负条件（[judger.cpp](../judger.cpp)） |
| --- | --- | --- | --- |
| **布阵** `phase="layout"` | `phase` (`"layout"`), `color` (`0`红/`1`蓝), `region` (有序 6 格 `[r,c]`) | `{"layout":[p0,p1,p2,p3,p4,p5]}`（1～6 全排列）或 `{"code":0..719}` | 数字越界、重复、长度不为 6 或 JSON 解析失败判负；双方均非法 `display.winner=2` |
| **走子** `phase="move"` | `phase` (`"move"`), `color` (`0`/`1`), `dice` (`1..6`), `board` (`5×5`整数), `red_code`, `blue_code`, `opp_code`, `lastx0`, `lasty0`, `lastx1`, `lasty1` | `{"x0":r0,"y0":c0,"x1":r1,"y1":c1}`（0-based 行列） | 无法解析、越界、方向不对、未恰好走一格或棋子编号不匹配当前 `dice` 均判 `INVALIDMOVE` 负 |

### 2.2 最易踩坑的坐标与符号映射表

| 概念 | Botzone 协议 / [judger.cpp](../judger.cpp) | 项目内部模型（[types.h](../include/einstein/types.h) / [rules.cpp](../src/core/rules.cpp)） | 转换公式 |
| --- | --- | --- | --- |
| 棋盘索引 | `board[row][col]`（`0..4`） | `board[y][x]`（`Position{x=列, y=行}`，`0..4`） | `x = col`，`y = row` |
| 走子字段 | `x0`=起点**行**, `y0`=起点**列**, `x1`=终点**行**, `y1`=终点**列** | `Move{from{x, y}, to{x, y}}` | `x0 = move.from.y`, `y0 = move.from.x`, `x1 = move.to.y`, `y1 = move.to.x` |
| 棋子编码 | `> 0` 红方 `1..6`，`< 0` 蓝方 `1..6`，`0` 空位 | `Piece{Color::Red/Blue, 1..6}`，`std::nullopt` | 正→红，负→蓝，绝对值→编号 |
| 红方出发顺序 | `RED_REGION`: `[0,0],[0,1],[0,2],[1,0],[1,1],[2,0]` | `redStart`: `{0,0},{1,0},{2,0},{0,1},{1,1},{0,2}` | 两者顺序**完全一一对应** |
| 蓝方出发顺序 | `BLUE_REGION`: `[4,4],[4,3],[4,2],[3,4],[3,3],[2,4]` | `initializeBoard`: `{4-x, 4-y}` | 两者顺序**完全一一对应** |

> [!WARNING]
> **上传平台前务必核对 Botzone I/O 封装格式**：[einstein.pdf](../einstein.pdf) 第 3 节与 [judger.cpp](../judger.cpp) 描述的是单回合短连接模式——程序从 `stdin` 读入**一行纯请求 JSON** 并向 `stdout` 写出一行响应 JSON。若课程公布在 Botzone 上启用了经典打包格式（`{"requests":[...],"responses":[...]}` 历史列表）或长连接模式（每回合之间输出 `>>>BOTZONE_REQUEST_KEEP_RUNNING<<<`），**只需在 `main.cpp` / `protocol.cpp` 最外层做一次多回合日志抽取即可**，内部决策接口完全不变。

---

## 三、阶段 1：补全 `adapters/botzone/protocol.cpp` 与 AI 入口

### 3.1 在 AI 模块增加 Botzone 专用接口

对应文件：[include/einstein/ai.h](../include/einstein/ai.h)、[src/ai/ai.cpp](../src/ai/ai.cpp)

1. **新增 `AiConfig makeBotzoneAiConfig()`**：
   - 返回 `AiStrategy::IterativeExpectiminimax`（`Hard` 竞赛配置），内置经 `training_plan.md` 验证的最优 4 维权重与 `scale`；
   - 设置专门针对评测机时限的 `SearchBudget`（例如 `maxDepth = 10`、`maxNodes = 0`，`timeLimit` 按课程公布的 Botzone 单步时限留出 **至少 30%～40% 安全余量**，如单步限 1000ms 时设为 `600 ms`）；
   - **零外部文件依赖**：所有参数直接硬编码为 C++ 常量，绝不从磁盘读取 `configs/*.txt`。
2. **新增 `Layout chooseAiLayout(Difficulty difficulty, std::mt19937& engine)`**：
   - 供本地控制台与 Botzone 共同复用：
     - `Easy` / `Normal`：调用 `sampleLayout(engine)` 随机布阵；
     - `Hard` / Botzone：在 [training_plan.md](training_plan.md) 第 7.3 节筛出 Top 布阵池之前，先返回一个合法且几何均衡的初始排列（例如把中大号子放在 `[1,1]` / `[0,2]` / `[2,0]` 的预设布局）；待优势布阵池筛出后直接从 Top 3～5 模板中等概率抽取。

### 3.2 完善 `adapters/botzone/protocol.cpp`

在 `adapters/botzone/protocol.cpp` 匿名命名空间内拆出四个职责单一的纯辅助函数（严禁向 `stdout` 打印任何调试文字，诊断全部写入 `errors`）：

1. **`std::optional<Color> parseColor(const Json::Value& value)`**：
   - 仅接受整数 `0`（`Color::Red`）或 `1`（`Color::Blue`）；注意拒绝布尔值或字符串。
2. **`bool validateLayoutRequest(const Json::Value& request, Color& outColor, std::string& err)`**：
   - 校验 `color` 合法；
   - 校验 `request["region"]` 为长度 6 的数组，每项为 `[r, c]` 二元整数数组，且与 `judger.cpp` 中对应阵营的 `RED_REGION` / `BLUE_REGION` 顺序一致；
   - 合法后调用 `chooseAiLayout(Difficulty::Hard, layoutEngine)` 生成 6 元排列并写入 `response["layout"]`。
3. **`std::optional<GameState> decodeMoveRequest(const Json::Value& request, std::string& err)`**：
   - 校验 `color`（`0`/`1`）、`dice`（`1..6` 整数）；
   - 校验 `request["board"]` 为 `5×5` 整数二维数组，每个元素 `code ∈ [-6, 6]`：
     - 用两个长度为 7 的 `bool` 数组检查红/蓝同编号棋子不重复；
     - 还原至 `state.board[r][c]`（即 `y = r, x = c`）；
   - 检验当前行动方场上至少存在 1 枚己方棋子，设置 `state.turn = *color`、`state.phase = Phase::NeedMove`、`state.dice = dice`。
4. **`std::optional<Move> selectSafeBotzoneMove(const GameState& state, std::mt19937& aiEngine, std::string& err)`**：
   - 先调用 `const auto legal = generateLegalMoves(state);`，若为空返回错误；
   - 先保底记录 `Move fallback = legal.front();`；
   - 调用 `chooseMove(state, makeBotzoneAiConfig(), aiEngine)`；
   - **双重合法性兜底**：若返回值空或 `!validateMove(state, *chosen)` 不成立，立即回退到 `fallback` 并记录诊断日志到 `errors`，确保任何情况下绝不向裁判输出 `INVALIDMOVE`。
5. **响应序列化**：
   - 用 `Json::StreamWriterBuilder`（`writer["indentation"] = "";`）向 `output` 输出紧凑单行 JSON（如 `{"x0":0,"y0":1,"x1":1,"y1":2}\n`），按 `x0 = move.from.y`, `y0 = move.from.x`, `x1 = move.to.y`, `y1 = move.to.x` 编码。

---

## 四、阶段 2：构建、样例与 `botzone_tests` 单元测试

### 4.1 增补静态请求样例（`tests/fixtures/`）

除现有的 [botzone_layout.json](../tests/fixtures/botzone_layout.json) 外，新增至少三份样例：
1. [botzone_move_red_first.json](../tests/fixtures/botzone_move_red_first.json)（即按 [einstein.pdf](../einstein.pdf) 第 3 节构造的标准首步样例，`color=0, dice=2`）；
2. `tests/fixtures/botzone_move_blue_split.json`（蓝方缺同号 `dice=4`，场上有 `B1, B3, B6`，验证只移动 `B3` 或 `B6` 且方向为左/上/左上）；
3. `tests/fixtures/botzone_move_win_in_one.json`（红方有棋子在 `[3,3]`，`dice` 命中该子，验证必直接进 `[4,4]` 获胜）；
4. `tests/fixtures/botzone_move_blue_win_in_one.json`（蓝方从 `[1,1]` 一步进 `[0,0]` 获胜）。

### 4.2 注册 `botzone_tests`（`CMakeLists.txt`）

在 [CMakeLists.txt](../CMakeLists.txt#L73-L87) 的 `if(EINSTEIN_BUILD_BOTZONE)` 代码块内，将 `protocol.cpp` 拆为可复用对象/静态库或直接链接进测试可执行文件 `botzone_tests`（`if(BUILD_TESTING)` 下注册 `add_test(NAME botzone COMMAND botzone_tests)`），覆盖：
- 红/蓝合法布局请求返回合法 1～6 排列，非法 `color`/`region` 返回非零退出码且 `stdout` 为空；
- 首步样例、蓝方缺号二选一样例、一步直接进 `[4,4]` / `[0,0]` 获胜样例，`x0/y0/x1/y1` 坐标换算精确且 `validateMove` 通过；
- 非法 JSON、缺失 `board`、重复编号、`dice=0` 均安全报错且不污染 `stdout`。

### 4.3 编译与单步冒烟命令

```bash
cmake -S . -B build/bot -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DEINSTEIN_BUILD_BOTZONE=ON -DBUILD_TESTING=ON
cmake --build build/bot --target all judger --parallel 2
ctest --test-dir build/bot --output-on-failure --no-tests=error

./build/bot/einstein_botzone < tests/fixtures/botzone_layout.json
./build/bot/einstein_botzone < tests/fixtures/botzone_move_red_first.json
```

---

## 五、阶段 3：对接课程裁判 `judger.cpp` 的本地整盘联调

### 5.1 裁判日志帧格式（来自 [judger.cpp#L16-L24](../judger.cpp#L16-L24)）

每推进一轮需要按以下结构维护 `log` 数组并喂给 `./build/bot/judger` 的标准输入：
- 初始启动：`{"log":[]}` → `judger` 输出 `command="request"`、`content["0"]`（红方 layout 请求）和 `content["1"]`（蓝方 layout 请求）；
- **第 1 步（布局）**：分别把 `content["0"]`、`content["1"]` 转为 JSON 行喂给红方与蓝方 `einstein_botzone`，得到 `resp0`、`resp1`；
  - 将裁判上一条完整输出包成 `{"output": judge_out}` 追加到 `log[0]`；
  - 将双方响应合并为 `{"0": {"response": resp0}, "1": {"response": resp1}}` 追加到 `log[1]`；
  - 把 `{"log": log}` 传给 `judger`，得到 `log[2]` 的红方首步请求；
- **第 2..N 步（走子循环）**：
  - 从最新 `judge_out["content"]` 判断本轮行动方键（`"0"` 或 `"1"`），取出对应请求传给该方 Bot 得到 `resp`；
  - 追加 `{"output": judge_out}`，再追加 `{player_key: {"response": resp}}`，再次调用 `judger`；
  - 直到 `judge_out["command"] == "finish"` 时停止，读取 `display["winner"]`（`0`=红、`1`=蓝、`2`=双负）。

### 5.2 本地自动联调驱动脚本与验收矩阵

[本地联调脚本](../scripts/judger_match.py)按裁判帧调度红蓝双方，每次请求启动独立进程，默认超时为 2 秒。在项目根目录运行 `python3 scripts/judger_match.py --check` 验证前三类用例，运行 `python3 scripts/judger_match.py --games 50` 执行批量验收。每批的逐盘日志和统计保存在独立目录。见[重放说明](../adapters/botzone/README.md#用课程裁判跑整盘)。

| 验收类别 | 测试场景 | 通过标准 |
| --- | --- | --- |
| **布阵协议兼容** | ① `layout` 数组 vs `{"code":0}`（升序）与 `{"code":719}`（降序）；② 注入重复/越界布局；③ 双方同时非法布局 | ① 棋盘一致；② 单方非法判负；③ 双方非法 `display.winner == 2` |
| **固定骰子与选子** | 按 [einstein.pdf](../einstein.pdf) 第 3 节与 [outline.md §5](../outline.md#5-botzone-接入裁判联调与上线流程) 验证红方首步与蓝方缺同号二选一 | 仅选择合法候选编号且移动方向完全正确 |
| **负面裁决验证** | 故意向 `judger` 注入非 JSON 字符串、越界走法、后退走法 | `judger` 正确终止并返回 `INVALID_INPUT` 或 `INVALIDMOVE` 判行动方负 |
| **批量自博弈压测** | 连续运行 **50～100 盘** `einstein_botzone` vs `einstein_botzone` | **0 次超时、0 次 `INVALIDMOVE`、0 次崩溃**；统计单步 `P95`/`P99`/`Max` 耗时确信远低于平台限制 |

本次 Release 本地验收设每次进程调用上限 2 秒。50 盘共 834 步，红胜 20 盘、蓝胜 30 盘，超时、非法走子和崩溃均为 0。Bot 单步端到端耗时 P95 为 301.83 ms，P99 为 302.18 ms，最大为 302.86 ms。将 50 份记录逐一送回课程裁判，重新计算的终局均与原记录一致。线上时限与线上耗时在阶段 4 验证。

---

## 六、阶段 4：Botzone 平台打包、提交与实战回归

### 6.1 单文件提交整合（推荐）

Botzone 线上通常以**单源码文件**编译提交（不支持多目录 CMake 工程），且课程裁判使用的是 `#include "jsoncpp/json.h"`（见 [judger.cpp#L8](../judger.cpp#L8) 与 [CMakeLists.txt#L81-L83](../CMakeLists.txt#L81-L83) 注释）。上传前需准备一份整合脚本或单文件版本（如 `botzone_submit.cpp`）：

1. 按依赖顺序合并核心源码（去重 `#pragma once` 与内部头文件引用）：
   `types.h` → `rules.h/.cpp` → `evaluation.h/.cpp` → `ai.h/.cpp` → `adapters/botzone/protocol.cpp` + `main.cpp`；
2. 核对 JsonCpp 头文件写法（在 Botzone C++ 环境一般为 `#include "jsoncpp/json.h"`，具体以比赛公告或 Botzone 评测测试为准）；
3. **本地用原生 `g++` 独立编译验证**（不经 CMake），并再次接入本地 `judger` 跑通至少 10 盘确认完全一致：
   ```bash
   g++ -O2 -std=c++17 -Wall -Wextra -Ibuild/bot/judger-compat botzone_submit.cpp -ljsoncpp -o build/bot/einstein_submit_test
   ```

### 6.2 上传前最终核对清单

- [ ] **语言与编译选项**：纯 C++17，无系统专属 API（跨平台标准库 + JsonCpp），不依赖任何本地文件路径或环境变量；
- [ ] **标准输出纯净**：除唯一一行合法 JSON 响应外，`stdout` 没有任何空格前缀、调试日志或棋盘打印；
- [ ] **超时与异常兜底**：`makeBotzoneAiConfig()` 留足时间余量，所有异常/预算耗尽均安全退回已验证的合法走法；
- [ ] **I/O 模式匹配**：上传后立刻在 Botzone 网页端点击测试对局，确认单局从 `layout` 到 `finish` 无格式报错（若平台包裹了历史 `requests`/`responses` 数组，按实际请求样例仅调整 `main.cpp` 外层解析即可）。

### 6.3 参赛、数据留存与持续迭代

1. 上传后先打一轮排名赛/测试对局，确认排名与稳定完赛；
2. 结合 [training_plan.md](training_plan.md) 第七节（阶段 4）：优先完成热路径零堆分配提速、深层权重调参及优势布阵池筛选，更新 `botzone_submit.cpp` 重新提交刷高胜率；
3. 按 [rules.docx](../rules.docx) 三、3 要求保存最终参赛源码、Bot ID/名称信息及 Botzone 有效对局记录（含关键败局复盘用例补入 [tests/ai_tests.cpp](../tests/ai_tests.cpp)），一并整理进 [docs/report.md](report.md) 随大作业提交。
