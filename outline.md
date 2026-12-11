# 爱因斯坦棋项目总览与开发规划

本文是项目的总览主文档，按**开发模块、三档 AI 算法设计流程与实际完成进度**组织。课程棋规共同依据 [rules.docx](rules.docx)、[einstein.pdf](einstein.pdf)（2026 年 11 月 18 日版）及课程裁判源码 [judger.cpp](judger.cpp)。

---

## 进度总览与文档索引

### 当前工程进度

| 模块 / 阶段 | 当前状态 | 已实现与已验证内容 | 待推进事项 |
| --- | --- | --- | --- |
| 环境与构建（`CMakeLists.txt`） | ✅ 已完成 | C++17 / CMake / Ninja、Debug & Release 构建、Botzone/Training 可选开关 | 交付前做干净环境打包构建检查 |
| 核心棋规（`einstein_core`） | ✅ 已完成 | 棋盘状态、三角形布阵、骰子选子、合法走法枚举、吃子（含自吃）、终局判定 | 无 |
| 对局控制与本地 CLI（`einstein_app` / `einstein_cli`） | ✅ 已完成 | 六项菜单、选色、**三档自选难度**、手动/`default`/`random` 布阵、先手提示、连续人机回合、AI 回合回显 | 无 |
| 暂停与存读档（`storage.cpp`） | ✅ 已完成 | `EINSTEIN 1 course_v1` + `DIFFICULTY` 读写、原子替换、坏档保护、不重掷已有骰子 | 无 |
| 三档 AI 与四种算法（`einstein_ai`） | ✅ 算法就绪 / ⏳ 待调优 | 4 维 $O(1)$ 特征评估、`RandomLegal` / `Greedy` / 2-ply `Expectiminimax` / `IterativeExpectiminimax` | 权重调优、`Normal` 55 开校准、`Hard` 热路径提速 |
| Botzone 适配与打包（`einstein_botzone`） | ✅ 本地联调完成 / 🚧 待上线 | 两阶段协议、直接/`requests` 双外壳、`_BOTZONE_ONLINE` 适配、`judger` 自博弈、单文件打包脚本 | 上传 Botzone 平台实测并留存有效对局记录 |
| 自动对局与参数调优（`einstein_sim` / `arena` / `tune`） | ✅ 阶段 0 底座已完成 / ⏳ 待调参 | 配置读写与归一化、100 步配对模拟器、`einstein_arena` CSV 导出、5 份配置与 `simulation` 测试已就绪 | 运行阶段 1 阶梯赛，阶段 2 为 `einstein_tune` 接入多候选搜索（见 [training_plan.md](docs/training_plan.md)） |
| 课程报告与验收交付（`docs/report.md`） | 🚧 草稿阶段 | 结构大纲已建立 | 补齐实测数据、分工说明与最终打包（截止 **2027-01-01**） |

### 专项文档导航

- **环境配置与编译运行**：[README.md](README.md)
- **算法参数训练、55 开校准与 `Hard` 提速路线**：[docs/training_plan.md](docs/training_plan.md)
- **Botzone 协议细节、裁判联调与平台打包**：[docs/botzone_plan.md](docs/botzone_plan.md) 与 [adapters/botzone/README.md](adapters/botzone/README.md)
- **课程规则 / 架构 / 测试 / 报告索引**：[docs/rules.md](docs/rules.md)、[docs/architecture.md](docs/architecture.md)、[docs/test_cases.md](docs/test_cases.md)、[docs/report.md](docs/report.md)

---

## 1. 课程规则与核心约定

1. **棋盘与三套坐标映射**（全项目严格统一）：

   | 场景 | 坐标系约定 | 红方起始 6 格 | 蓝方起始 6 格 |
   | --- | --- | --- | --- |
   | **本地输入与显示** | 1-based `(x列, y行)`，`x,y ∈ 1..5`，左上 `(1,1)` | `(1,1) (2,1) (3,1) (1,2) (2,2) (1,3)` | `(5,5) (4,5) (3,5) (5,4) (4,4) (5,3)` |
   | **内部数据表示** | 0-based `board[y][x]`，`Position{x, y}` | `{0,0} {1,0} {2,0} {0,1} {1,1} {0,2}` | `{4,4} {3,4} {2,4} {4,3} {3,3} {4,2}` |
   | **Botzone 协议** | 0-based `[row, col]`，正数红/负数蓝 | `[0,0] [0,1] [0,2] [1,0] [1,1] [2,0]` | `[4,4] [4,3] [4,2] [3,4] [3,3] [2,4]` |

2. **布阵与先手**：每方 1～6 号棋子各一枚，每格最多一枚；固定**红方先手**，新局须明示双方阵营与先手归属。
3. **掷骰与选子**：每回合只掷一次六面骰；同号己子在场必须选它，否则分别取**小于点数的最大存活编号**和**大于点数的最小存活编号**（均存在时任选其一，仅一侧存在时必选该侧）。输入错误、暂停、返回菜单或读档**均不得重掷**。
4. **移动、吃子与胜负**：红方仅可右 `(1,0)`、下 `(0,1)`、右下 `(1,1)` 走一格；蓝方仅可左 `(-1,0)`、上 `(0,-1)`、左上 `(-1,-1)` 走一格。落点有子**必须吃掉（包括己方棋子）**。每次移动后立即检查：到达对方角点（红 `(5,5)` / 蓝 `(1,1)`）或对方已无棋子即胜（进入对方其余五个起始格仅作普通移动/吃子处理）。对局只有胜负，没有和棋。

---

## 2. 模块化架构与开发进度

### 2.1 依赖关系与目录结构

```text
apps/cli_main.cpp ── console_ui ── game_controller ── rules + dice + storage + ai
apps/arena_main.cpp / tune_main.cpp ── simulation ── rules + ai + evaluation
adapters/botzone/main.cpp ── protocol ── rules + ai + evaluation
```

```text
einstein/
├── include/einstein/          公共接口：types, rules, evaluation, ai, dice, game_controller, storage, console_ui, simulation
├── src/
│   ├── core/rules.cpp         ✅ 棋规核心（建盘、选子、校验、走法枚举、吃子、胜负）
│   ├── ai/                    ✅ evaluation.cpp（4 特征评估）+ ai.cpp（三档策略与四种算法）
│   ├── app/                   ✅ dice.cpp（独立骰流）+ game_controller.cpp（状态机、人类/AI 回合控制）
│   ├── io/storage.cpp         ✅ 原子写盘与严格校验读盘
│   ├── ui/console_ui.cpp      ✅ 菜单、三档难度选择、布阵、连续人机回合、电脑回显
│   └── training/simulation.cpp ✅ 无界面单局、红蓝配对与统计
├── apps/                      ✅ cli_main.cpp、arena_main.cpp（配对赛）、tune_main.cpp（基线评估）
├── adapters/botzone/          ✅ main.cpp, protocol.h/.cpp, README.md
├── scripts/                   ✅ judger_match.py（裁判自动联调）, bundle_botzone.py（单文件打包）
├── configs/                   ✅ 五份 AI 配置与 experiments/{train,validation,test}.txt
├── tests/                     ✅ env_check, rules, controller, storage, ai, move, simulation, botzone + fixtures/
└── docs/                      规划、联调、训练与报告文档
```

### 2.2 各模块设计要点与完成情况

1. **核心棋规模块（`einstein_core`，✅ 已完成）**
   - [types.h](include/einstein/types.h)：定义 `Color`、`Phase`（`NeedRoll` / `NeedMove` / `Finished`）、`Difficulty`（`Easy` / `Normal` / `Hard`）、`Position`、`Piece`、`Move`、`Board`、`GameState` 与 `Session`（默认 `difficulty = Difficulty::Normal`），并提供 `difficultyName` 与 `colorName`。
   - [rules.h](include/einstein/rules.h) / [rules.cpp](src/core/rules.cpp)：实现 `sampleLayout`、`initializeBoard`、`getSelectablePieces`、`validateMove`、`generateLegalMoves`（直接做坐标边界判断，避免冗余全盘扫描）、`checkWinner`、`applyMove`（全部在状态副本上纯函数推进）。

2. **对局控制与独立随机流（`einstein_app`，✅ 已完成）**
   - [dice.h](include/einstein/dice.h) / [dice.cpp](src/app/dice.cpp)：`rollDice(engine)` 均匀生成 1～6。
   - [game_controller.h](include/einstein/game_controller.h) / [game_controller.cpp](src/app/game_controller.cpp)：
     - `startNewGame` 校验布阵成功后才替换会话；
     - `rollIfNeeded` 确保同一回合只掷一次骰子；
     - `submitHumanMove` 与 `playAiTurn`（返回 `AiTurnApplied`，保留已被 `applyMove` 清空的本回合 `dice`、所动 `Piece`、候选列表与起终点坐标，供终端回显）。

3. **本地终端交互与入口（`einstein_cli`，✅ 已完成）**
   - [console_ui.h](include/einstein/console_ui.h) / [console_ui.cpp](src/ui/console_ui.cpp)、[cli_main.cpp](apps/cli_main.cpp)：
     - 维护三套互不干扰的 `std::mt19937` 引擎：`diceEngine`、`layoutEngine`、`aiEngine`；
     - 新局流程 `promptHumanColor` → `promptDifficulty`（`1 Easy` / `2或回车 Normal` / `3 Hard`）→ `promptLayout`（手动 / `default` / `random`），任意步骤输 `menu` 返回均保留原有暂停会话；
     - 开局打印双方阵营、AI 随机布局、先手归属与当前难度；`playSession` 内连续交替执行人类与电脑回合，AI 落子后完整打印候选、点数、棋子、1-based 起终点 `(x1,y1) -> (x2,y2)`、吃子信息与更新后棋盘。

4. **存档与恢复模块（`einstein_app`，✅ 已完成）**
   - [storage.h](include/einstein/storage.h) / [storage.cpp](src/io/storage.cpp)：
     - 文本格式头为 `EINSTEIN 1 course_v1`，在 `HUMAN` 与 `TURN` 之间保存 `DIFFICULTY Easy|Normal|Hard`（存档内部通过 `saveColorName` 固定写大写 `RED`/`BLUE`，与终端首字母大写显示解耦）；
     - 写入先落同目录临时目录再原子 `rename` 替换；读取经 `loadSession` + `validateSession` 严格校验，任何缺失、错行、重复编号或矛盾状态均返回错误且保留当前对局。

5. **AI 决策模块（`einstein_ai`，✅ 算法实现已完成 / ⏳ 调优待做）**
   - 详见第 3 节。

6. **Botzone 适配与打包工具（`einstein_botzone`，✅ 本地链路完成 / 🚧 待上线实测）**
   - 详见第 5 节与 [docs/botzone_plan.md](docs/botzone_plan.md)。

7. **离线训练与评估模块（`einstein_sim` / `einstein_arena` / `einstein_tune`，✅ 阶段 0 已完成）**
   - 详见第 4 节与 [docs/training_plan.md](docs/training_plan.md)。

---

## 3. AI 算法与三档难度设计流程

项目按“**本地陪练重可玩性与 55 开体感，Botzone 竞赛级引擎精益求精**”的原则设计了三档难度，共用一套 $O(1)$ 特征评估底座与逐层递进的决策算法。

### 3.1 难度定位与配置参数总览

| 难度 / 策略名 | 代码枚举 (`AiStrategy`) | 搜索深度与预算 | 定位与设计取舍 |
| --- | --- | --- | --- |
| 测试基线 | `RandomLegal` | 均匀随机合法走法 | 仅用于离线评估最低基线与流程验证 |
| **Easy** | `Greedy` | 1-ply（走 1 步评估） | 本地入门难度，逻辑直观、响应瞬时，不需训练 |
| **Normal**（默认） | `Expectiminimax` | 固定 2-ply（己方 1 步 + 对手 6 面骰应手） | 本地默认主力难度，目标与普通人类玩家约 **55 开**；支持 `noise` 柔化选步 |
| **Hard**（本地） | `IterativeExpectiminimax` | 迭代加深至 `maxDepth=8`，限时 `300 ms` | 本地高难挑战档，保留较短交互等待 |
| **Hard（Botzone）** | `IterativeExpectiminimax` | 迭代加深至 `maxDepth=10`，限时 `600 ms`（`makeBotzoneAiConfig`） | **竞赛精益求精主体**：对应平台 1s/256MB（首回合 2s）限制，留足 400ms 安全余量 |

### 3.2 共用评估函数底座（[evaluation.cpp](src/ai/evaluation.cpp)，✅ 已实现）

1. **终局优先判定**：若状态已有胜者，直接返回 `+1.0`（己胜）或 `-1.0`（己负），不与静态评分混用。
2. **$O(6)$ 有效选中概率 $p_i$**：在 `measureSide` 中一次枚举骰面 $1 \dots 6$（同号存活 `+1/6`；缺失时单侧存活 `+1/6`，双侧存活各 `+1/12`），精准算出每枚存活子的实际出手概率（$\sum p_i = 1$）。
3. **四项低开销特征**（均归一化至 $[-1, 1]$，不在搜索叶节点重复调用走法枚举）：

   | 特征字段 | 定义（评价方 `perspective` 视角） | 默认起步权重 | 设计作用 |
   | --- | --- | --- | --- |
   | `expectedProgress` | 双方 $\sum p_i \cdot \left(1 - \frac{\text{distanceToGoal}(pos_i)}{4}\right)$ 之差 | `0.45` | **核心特征**，天然奖励“吃掉己方挡路/落后子以提高主力选中概率”的战术 |
   | `threat` | 双方 $\max_i \big(\text{prog}_i^2 \cdot (0.5 + 0.5\,p_i)\big)$ 之差 | `0.25` | 捕捉单兵临门突进威胁，防止均值掩盖急性危机 |
   | `winInOne` | 枚举 6 面骰，有子距角点为 1 或敌仅剩 1 子且一步可吃即计胜，除以 6 取差 | `0.30` | $O(1)$ 刻画下一回合一步绝杀概率 |
   | `material` | $(\text{己方子数} - \text{对方子数}) / 6$ | `0.00` | 少子常提高主力集中度，允许调参权重为负或 0 |

4. **非线性映射**：`evaluate = std::tanh(scale * (w · f))`（默认 `scale = 1.60`），配合 $\sum |w_k| = 1$ 约束，保证非终局估值严格位于 $(-0.96, +0.96)$ 内，永不与终局 $\pm 1.0$ 混淆。

### 3.3 四种算法的递进实现流程（[ai.cpp](src/ai/ai.cpp)）

1. **`RandomLegal`（`chooseRandomLegalMove`）**：调用 `generateLegalMoves`，在合法集合上用策略随机引擎均匀抽取。
2. **`Easy` — `Greedy`（`chooseGreedyMove`）**：对每步合法走法调用 `applyMove` 产生后继状态并调用 `evaluate`，优先选中 `+1.0` 立即获胜走法；在 `1e-6` 容差内的同分走法之间随机打破平局。
3. **`Normal` — 2-ply `Expectiminimax`（`chooseNormalMove`）**：
   - 根节点若仅 1 个合法走法或存在一步必胜走法，直接返回；
   - 在 `scoreAfterRootMove` 中对对手接下来的未知骰子做**等价骰面合并**（`groupEquivalentDice`：将候选子集合相同的骰面合并搜索并按出现次数加权，数学完全等价且中残局提速 2～6 倍），对每种骰面取对手最小化估值后按 `count / 6.0` 求期望；
   - 支持可选校准噪声 `noise`：仅对 `score > -0.99` 的走法叠加 `[-noise, +noise]` 均匀扰动并限幅在 `[-0.985, 0.985]`，既可柔化选步实现 55 开，又绝对防止噪声把必败步（`-1.0`）排在安全步前面。
4. **`Hard` — 迭代加深 Expectiminimax（`searchHardMove`）**：
   - 先保底取 `legal.front()` 作兜底，一步必胜直接短路；
   - 外层按 `depth = 1 .. maxDepth` 迭代加深；内层 `searchValue` 统一以根节点视角交替执行 `max`（己方）、`min`（对手）和 `groupEquivalentDice` 期望（机会节点）；
   - 通过 `budgetExhausted` 同时监控单调时钟 `deadline` 与节点上限 `maxNodes`：**一旦某层在完成前超时或超节点，立即丢弃未完成层的结果，仅更新并采用上一完整完成层的最优解**，确保决策绝对安全可靠。
   - **后续优化空间**：在 `searchHardMove` 内部改为紧凑棋盘与栈上 `std::array`（消除热路径 `std::vector` 堆分配与完整 `Board` 拷贝）、增加走法排序与（可选）紧凑置换表 / Star1 边界剪枝，以在 `600 ms` 内进一步推深搜索层数。

### 3.4 AI 布阵策略（`chooseAiLayout`）

- **`Easy` / `Normal`**：调用 `sampleLayout` 随机合法布阵，避免玩家背板。
- **`Hard` / Botzone**：当前暂返回 `orderedLayout` 占位，后续按 [training_plan.md](docs/training_plan.md) 通过大规模配对赛从候选中筛选 Top 3～5 优势布局池随机选用。

---

## 4. 参数训练与 55 开校准路线

详细可执行的命令、配置格式与验收表维护在 [docs/training_plan.md](docs/training_plan.md)，核心路线分五步：

1. **阶段 0（训练底座，✅ 已完成）**：已完成 [configs/ai_default.txt](configs/ai_default.txt) 等 5 份 12 键配置及 `loadAiConfig` / `saveAiConfig` / `normalizeWeights`；已完成 `simulation.cpp` 100 步配对模拟器（配对互换红蓝先手、以场景得分 $s_i \in \{0, 0.5, 1\}$ 计算均值与 95% CI 及耗时分位）、`einstein_arena` 明细 CSV 导出、`einstein_tune` 双套零重叠校验底座及 `simulation_tests.cpp`。三套场景已固定为训练 300 组、验证 500 组、终测 1,000 组。
2. **阶段 1（基准阶梯赛）**：用手工起步权重跑 `Easy vs RandomLegal`、`Normal vs Easy`、`Hard vs Normal`，验证强度单调递增及 `Hard` 当前完成深度与耗时基线。
3. **阶段 2（`Normal` 轻量两段调参）**：在 $\sum |w_k| = 1$ 约束下于 `train.txt` 做 18～24 组大跨度粗筛 → Top 3 在 `validation.txt` 做 `±0.10` 微调与 `scale` 扫描 → `test.txt` 2,000 盘独立终测定版。
4. **阶段 3（`Normal` 人机 55 开体感校准）**：使用本地 CLI 红蓝各半试玩 10～20 盘；若人类胜率稳定在 **45%～55%** 直接定版，若偏高/偏低则微调 `Normal` 的 `noise`（已带必败步保护）或浅层预算。
5. **阶段 4～5（`Hard` 精益求精与常量固化）**：优先做搜索热路径零堆分配提速与压测，再针对深层搜索独立调参、筛选 Botzone 优势布阵池；最终将三档与 Botzone 最优参数固化进 `makeAiConfig` / `makeBotzoneAiConfig` / `chooseAiLayout` 常量（零外部文件依赖），并把真实 CSV 实验数据填入 [docs/report.md](docs/report.md)。

---

## 5. Botzone 接入、裁判联调与上线流程

完整接口规范、故障排查与打包步骤见 [docs/botzone_plan.md](docs/botzone_plan.md) 和 [adapters/botzone/README.md](adapters/botzone/README.md)：

1. **双模式协议兼容**（[adapters/botzone/protocol.cpp](adapters/botzone/protocol.cpp)，✅ 已实现）：
   - 内层严格遵循课程 [einstein.pdf](einstein.pdf) 第 3 节与 [judger.cpp](judger.cpp)（坐标换算 `x0 = from.y, y0 = from.x, x1 = to.y, y1 = to.x`）；
   - 外层自动识别 Botzone 标准 `{"requests":[...],"responses":[...]}` 历史包装（输出 `{"response":...}`）与本地裁判单行直传格式；
   - 线上线下统一使用新版 `JsonCpp` 的 `CharReaderBuilder` / `StreamWriterBuilder`（仅头文件按 `_BOTZONE_ONLINE` 自动切换 `"jsoncpp/json.h"` 或 `<json/json.h>`），输出单行紧凑 JSON 并 `flush()`，同时提供合法步 `fallback` + `validateMove` 双重防判负兜底。
2. **本地自动化测试与裁判压测**（✅ 已通过）：
   - [tests/botzone_tests.cpp](tests/botzone_tests.cpp) + `tests/fixtures/` 覆盖直传、包装、坐标转换与非法请求拒绝；
   - [scripts/judger_match.py](scripts/judger_match.py) 按常规 1 秒（首回合 `layout` 2 倍即 2 秒）严格模拟平台时限，完成固定判罚校验（`--check`）与整盘自博弈回归。
3. **单文件打包与线上提交**（✅ 脚本已验证 / 🚧 待上线）：
   - 运行 `python3 scripts/bundle_botzone.py` 一键生成零外部依赖单文件 [build/bot/botzone_submit.cpp](build/bot/botzone_submit.cpp)，已在 `/tmp` 隔离环境分别通过本地模式与 `-D_BOTZONE_ONLINE` 模式的编译、样例及 `judger` 整盘校验；
   - **上线前操作**：在 Botzone 创建 **C++17 / JSON 交互 / 非长时运行** Bot 并上传单文件，实打测试局验证并留存有效对局记录与 Bot 信息用于交作业。

---

## 6. 全局阶段进度与测试验收

### 6.1 分阶段里程碑

| 阶段 | 核心任务 | 当前进度 |
| --- | --- | --- |
| 0 环境 | 工具链、CMake + Ninja 工程构建与 `env_check` | ✅ 已完成 |
| 1 核心 | 棋规数据类型、布阵、选子、走法枚举、吃子与胜负 | ✅ 已完成 |
| 2 对局 | 状态机、独立随机流、三档难度菜单、连续人机回合与电脑回显 | ✅ 已完成 |
| 3 恢复 | `EINSTEIN 1 course_v1` + `DIFFICULTY` 原子存盘与坏档恢复 | ✅ 已完成 |
| 4 策略 | 4 特征评估、三档难度、四种决策算法、预算保护与噪声护栏 | ✅ 算法实现完成；⏳ 热路径提速与布阵池待做 |
| 5 调优 | `einstein_sim` / `arena` / `tune` 底座已通；运行阶段 1 阶梯赛，阶段 2 起接入调参循环并开展后续实验 | ✅ 阶段 0 底座已完成（[docs/training_plan.md](docs/training_plan.md)） |
| 6 交付 | 干净环境验证、实验报告（[docs/report.md](docs/report.md)）、个人分工与答辩材料 | 🚧 进行中（截止 **2027-01-01**） |
| 7 参赛 | Botzone 协议适配、裁判联调、单文件打包、平台实战与记录留存 | ✅ 本地全链路完成；🚧 待平台实测与刷分迭代 |

### 6.2 自动化测试与构建命令

在根目录执行以下两套主构建（及可选的训练构建）即可一键核查全部本地、训练、AI 与 Botzone 测试：

```bash
# 1. 日常 Debug 构建与核心 6 项测试
cmake -S . -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug --parallel 2
ctest --test-dir build/debug --output-on-failure --no-tests=error

# 2. Botzone Release 构建、裁判联调与 8 项测试
cmake -S . -B build/bot -G Ninja -DCMAKE_BUILD_TYPE=Release -DEINSTEIN_BUILD_BOTZONE=ON -DBUILD_TESTING=ON
cmake --build build/bot --target all judger --parallel 2
ctest --test-dir build/bot --output-on-failure --no-tests=error

# 3. 训练底座 Release 构建与 7 项测试（含 simulation）
cmake -S . -B build/train -G Ninja -DCMAKE_BUILD_TYPE=Release -DEINSTEIN_BUILD_TRAINING=ON -DBUILD_TESTING=ON
cmake --build build/train --parallel 2
ctest --test-dir build/train --output-on-failure --no-tests=error
```

| 测试套 (`CTest`) | 源码位置 | 覆盖的验收重点 |
| --- | --- | --- |
| `env_check` | [tests/env_check.cpp](tests/env_check.cpp) | C++17 工具链与 `<optional>` 基础可用性 |
| `rules` | [tests/rules_tests.cpp](tests/rules_tests.cpp) | 随机/非法布阵、同号与缺号选子、`generateLegalMoves` 与 `validateMove` 穷举等价 |
| `controller` | [tests/controller_tests.cpp](tests/controller_tests.cpp) | 新局难度保留、失败不破坏旧局、同回合只掷一次、`playAiTurn` 合法提交与守卫 |
| `storage` | [tests/storage_tests.cpp](tests/storage_tests.cpp) | 存档头校验、三档难度往返读写、大写阵营保留、坏 `DIFFICULTY` 字段拒绝 |
| `ai` | [tests/ai_tests.cpp](tests/ai_tests.cpp) | 权重归一化、配置 12 键读写校验、4 特征与终局优先、`Easy`/`Normal`/`Hard` 选步、预算回退、`noise` 防送子 |
| `moves` | [tests/move_tests.cpp](tests/move_tests.cpp) | 菜单、选色/选难度/布阵取消保护、暂停保存恢复、连续人机回合、吃子与胜负集成 |
| `simulation` | [tests/simulation_tests.cpp](tests/simulation_tests.cpp) | 配对赛、`SE`/95% CI 统计、`Hard` 深度/节点分侧统计及坏骰中止（需 `-DEINSTEIN_BUILD_TRAINING=ON`） |
| `botzone` | [tests/botzone_tests.cpp](tests/botzone_tests.cpp) | 布局/走子协议、直传与 `requests` 包装外壳、`[row,col]` 换算、非法输入纯净报错 |
| `botzone_judger` | [scripts/judger_match.py](scripts/judger_match.py) | `code 0/719` 布局等价、固定红蓝骰、非法判罚及 1s/2s 时限裁判联调 |

### 6.3 课程最终交付提醒

- 按 [rules.docx](rules.docx) 与 [einstein.pdf](einstein.pdf) 第 2 节：材料提交截止日期为 **2027 年 1 月 1 日**，未按要求参加 Botzone 比赛原则上最高评 **8.5 分**；
- [docs/report.md](docs/report.md) 须如实记录数据结构、模块划分、规则与 AI 算法依据、真实对比实验数据（不得虚构未运行的数据）、Botzone 对局情况、已知问题、AI 编程工具使用说明及两人分工（按函数注明作者）。
