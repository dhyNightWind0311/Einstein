# 项目模块架构与接口手册

本文按照当前已接通的代码模块逐一整理所有公共类型、核心函数及关键内部辅助函数，详细说明**传参规则、实现效果、返回值语义与典型调用方**。各模块总体关系与进度概览另见 [outline.md](../outline.md#2-模块化架构与开发进度)。

---

## 一、总体分层与设计约束

### 1.1 模块依赖链

```text
apps/cli_main.cpp ── console_ui ── game_controller ── rules + dice + storage + ai
                                                       │
adapters/botzone/main.cpp ── protocol ─────────────────┴── evaluation + rules
                                                       │
apps/arena_main.cpp / tune_main.cpp ── simulation（待实现）
```

对应的 CMake 库目标（[CMakeLists.txt](../CMakeLists.txt)）：
- `einstein_core`（`rules.cpp`）← 无上层依赖；
- `einstein_ai`（`evaluation.cpp`、`ai.cpp`）← 链接 `einstein_core`；
- `einstein_app`（`game_controller.cpp`、`dice.cpp`、`storage.cpp`）← 链接 `einstein_core` 与 `einstein_ai`；
- `einstein_cli`（`cli_main.cpp`、`console_ui.cpp`）← 链接 `einstein_app`；
- `einstein_botzone_protocol`（`protocol.cpp`）← 链接 `einstein_ai` 与 `JsonCpp::JsonCpp`，再由 `einstein_botzone`（`adapters/botzone/main.cpp`）链接。

### 1.2 四项架构不变量

1. **棋规纯函数化**：`rules.cpp` 不依赖终端流、文件流、随机数全局状态或平台协议；`applyMove` 永远在 `GameState` 副本上演算，校验失败绝不修改输入。
2. **三套随机流隔离**：`cli_main.cpp` 与模拟器分别为**掷骰（`diceEngine`）**、**布阵（`layoutEngine`）**和**AI 决策平局/噪声（`aiEngine`）**维护独立 `std::mt19937`，AI 搜索不得消耗真实对局的骰流。
3. **三套坐标严格隔离**：
   - 本地 UI 输入/显示：1-based `(x列, y行)`，`1..5`；
   - 内部核心数据结构：0-based `Position{x, y}`，按 `board[y][x]` 访问，`0..4`；
   - Botzone 协议与 `judger.cpp`：0-based `[row, col]`，走子字段 `x0/y0/x1/y1` 对应 `from.y/from.x/to.y/to.x`。
4. **存档大写与 UI 首字母大写解耦**：UI 展示使用 `colorName()`（`"Red"`/`"Blue"`）与 `difficultyName()`（`"Easy"`/`"Normal"`/`"Hard"`）；存档层内部单独使用 `saveColorName()` 保持 `"RED"`/`"BLUE"`，避免显示改动破坏存档格式。

---

## 二、基础数据类型模块（`include/einstein/types.h`）

对应文件：[include/einstein/types.h](../include/einstein/types.h)

| 类型 / 常量 / 函数 | 定义与字段说明 | 约束与用途 |
| --- | --- | --- |
| `enum class Color` | `Red`, `Blue` | 表示阵营与行动方；红方固定先手 |
| `enum class Phase` | `NeedRoll`, `NeedMove`, `Finished` | 回合阶段机：`NeedRoll` 时 `dice` 必须为空；`NeedMove` 时 `dice ∈ [1,6]`；`Finished` 时 `winner` 有值且不接受走子 |
| `enum class Difficulty` | `Easy`, `Normal`, `Hard` | 本地 AI 三档难度预设枚举 |
| `difficultyName(Difficulty)` | `inline constexpr std::string_view` | 传入有效枚举返回 `"Easy"` / `"Normal"` / `"Hard"`；越界强转枚举返回空视图 `""`（存档校验利用此特性拒收非法枚举） |
| `colorName(Color)` | `inline constexpr std::string_view` | 返回用于终端界面的 `"Red"` / `"Blue"`；越界返回空视图 |
| `struct Position` | `int x; int y;` | 内部 0-based 坐标，`x` 为列（左→右 `0..4`），`y` 为行（上→下 `0..4`） |
| `struct Piece` | `Color color; int number;` | `number ∈ [1, 6]` |
| `struct Move` | `Position from; Position to;` | 走子动作，不冗余存编号（由 `board[from.y][from.x]` 推导） |
| `boardSize` / `Layout` / `Board` | `boardSize = 5`；`std::array<int, 6>`；`5×5 std::optional<Piece>` | `Board` 按 `board[y][x]` 索引，空格为 `std::nullopt`，是棋子位置的唯一事实来源 |
| `struct GameState` | `board`, `turn=Red`, `phase=NeedRoll`, `dice`, `winner` | 完整棋局快照，无 I/O 资源 |
| `struct Session` | `game`, `human=Red`, `selectedPiece=nullopt`, `difficulty=Normal` | 本地会话封装：`!game` 表示尚无活动对局；`selectedPiece` 仅在玩家选子后、走子前暂存所选编号 |

---

## 三、棋规核心模块（`include/einstein/rules.h` & `src/core/rules.cpp`）

对应文件：[include/einstein/rules.h](../include/einstein/rules.h)、[src/core/rules.cpp](../src/core/rules.cpp)

| 函数签名 | 传参规则 | 实现效果与返回值语义 | 调用方 |
| --- | --- | --- | --- |
| `Layout sampleLayout(std::mt19937& layoutEngine)` | 传入独立的布局随机引擎 `layoutEngine` | 复制 `orderedLayout` `{1,2,3,4,5,6}` 后用 `std::shuffle` 洗牌，返回 1～6 的合法随机全排列 | `cli_main`、`chooseAiLayout` |
| `std::optional<Board> initializeBoard(const Layout& red, const Layout& blue)` | `red`、`blue` 分别对应红蓝双方起始 6 格的编号排列 | 用 `std::is_permutation` 校验两排列是否均为 1～6 全排列；合法则按红方 `{0,0},{1,0},{2,0},{0,1},{1,1},{0,2}`、蓝方镜像 `{4-x, 4-y}` 建盘并返回 `Board`，否则返回 `std::nullopt` | `startNewGame` |
| `std::vector<int> getSelectablePieces(const Board& board, Color color, int dice)` | `dice` 需在 `1..6`；`color` 为待行动方 | 扫描棋盘：若存在同号己子直接返回 `{dice}`；否则记录 `< dice` 最大值 `lower` 与 `> dice` 最小值 `upper` 并依次放入结果（最多 2 个，无子或 `dice` 非法返回 `{}`） | `validateMove`、`generateLegalMoves`、`playSession`、`playAiTurn`、`validateSession` |
| `std::optional<std::string> validateMove(const GameState& game, const Move& move)` | 任意 `GameState` 与待检验 `Move` | 依次校验：`phase == NeedMove`、`dice ∈ [1,6]`、起终点在 `[0,4]` 内、起点有己方棋子、编号在 `getSelectablePieces` 候选内、位移为己方合法三方向一格。合法返回 `std::nullopt`，否则返回具体可读英文错误提示 | `applyMove`、`selectSafeBotzoneMove` |
| `std::vector<Move> generateLegalMoves(const GameState& game)` | 只读 `GameState`（仅当 `phase == NeedMove` 且 `dice` 合法时非空） | 调用 `getSelectablePieces` 取得候选编号，枚举对应棋子朝己方三个允许方向的位移并做直接越界过滤，收集全部合法 `Move`（预分配 `candidates.size() * 3`，不再重复全盘调用 `validateMove`）；非走子阶段或无候选返回 `{}` | `ai.cpp`、`selectSafeBotzoneMove` |
| `std::optional<Color> checkWinner(const Board& board, Color mover)` | `mover` 为**刚完成移动的一方** | 检查 `mover` 是否已占领对方角点（红 `[4,4]` / 蓝 `[0,0]`），或对方在棋盘上是否已无棋子；满足任一条件返回 `mover`，否则返回 `std::nullopt` | `applyMove`、`validateSession` |
| `MoveResult applyMove(const GameState& game, const Move& move)` | `MoveResult = std::variant<AppliedMove, std::string>` | 先调 `validateMove`；失败直接返回错误字符串。合法则复制 `game`，将起点棋子移至终点并记录原终点被吃子 `captured`（敌我均吃），调用 `checkWinner` 并清空 `dice`：若分出胜负则置 `phase = Finished`、`winner = game.turn`（不换方）；否则切换 `turn` 并置 `phase = NeedRoll`。返回 `AppliedMove{next, captured}` | `submitHumanMove`、`playAiTurn`、`ai.cpp` 内部试走 |

---

## 四、骰子与对局控制模块（`dice.h`、`game_controller.h`）

对应文件：[include/einstein/dice.h](../include/einstein/dice.h)、[src/app/dice.cpp](../src/app/dice.cpp)、[include/einstein/game_controller.h](../include/einstein/game_controller.h)、[src/app/game_controller.cpp](../src/app/game_controller.cpp)

1. **`int rollDice(std::mt19937& engine)`**
   - 传参：独立掷骰随机引擎 `engine`。
   - 效果与返回：使用 `std::uniform_int_distribution<int>{1, 6}` 返回 `[1, 6]` 均匀分布整数。

2. **`bool startNewGame(Session& session, Color human, const Layout& red, const Layout& blue, Difficulty difficulty = Difficulty::Normal)`**
   - 传参：目标会话引用 `session`、人类阵营 `human`、红蓝排列与可选难度 `difficulty`（默认 `Normal`）。
   - 效果与返回：先调 `initializeBoard(red, blue)`；若非法返回 `false` 并**完整保留原有 `session`**；若合法则用新 `GameState`（红先手、`NeedRoll`、无骰子/胜者）、`human`、清空的 `selectedPiece` 及 `difficulty` 替换 `session`，返回 `true`。

3. **`std::optional<int> rollIfNeeded(Session& session, const std::function<int()>& nextRoll)`**
   - 传参：`session` 与按需调用的掷骰回调 `nextRoll`（仅在确实需要掷骰时触发一次，方便测试计数和避免重复消费）。
   - 效果与返回：若 `!session.game` 或 `phase == Finished` 返回 `std::nullopt`（不调用回调）；若已是 `Phase::NeedMove` 直接返回已保存的 `game.dice`（不重掷）；若处于 `Phase::NeedRoll` 则调用一次 `nextRoll()`，仅当点数在 `1..6` 时写入 `game.dice`、切至 `Phase::NeedMove` 并返回该点数，非法点数返回 `std::nullopt` 且保持状态不变。

4. **`MoveResult submitHumanMove(Session& session, const Move& move)`**
   - 传参：当前会话 `session` 与玩家输入的 `move`。
   - 效果与返回：先校验 `session.game` 存在且 `turn == session.human`（否则返回错误文本）；随后委托 `applyMove(*session.game, move)`，仅在返回 `AppliedMove` 时更新 `session.game = applied->next` 并清空 `session.selectedPiece`，失败不改任何状态。

5. **`AiTurnResult playAiTurn(Session& session, const std::function<int()>& nextRoll, const AiMoveChooser& chooseAiMove)`**
   - 类型定义：`AiMoveChooser = std::function<std::optional<Move>(const GameState&, Difficulty)>`；`AiTurnResult = std::variant<AiTurnApplied, std::string>`；其中 `AiTurnApplied` 包含 `dice`、`movedPiece`、`move`、`applied`（`AppliedMove`）及 `candidates`。
   - 传参规则：`chooseAiMove` 只接收只读 `GameState` 与 `Difficulty`，由外部注入具体算法和 `aiEngine`。
   - 效果与返回：依次校验有局、未终局且 `turn != session.human`；调用 `rollIfNeeded`（兼容读档已掷骰局面）；记录当前 `candidates` 后调用 `chooseAiMove(game, session.difficulty)`；再用 `applyMove` 校验并落子（非法决策直接拦截并返回错误文本而不破坏 `session`）；成功后提交 `session.game`、清空 `selectedPiece`，返回包含本回合完整回显字段的 `AiTurnApplied`。

---

## 五、存读档模块（`include/einstein/storage.h` & `src/io/storage.cpp`）

对应文件：[include/einstein/storage.h](../include/einstein/storage.h)、[src/io/storage.cpp](../src/io/storage.cpp)

### 5.1 存档文件格式（`EINSTEIN 1 course_v1`）

```text
EINSTEIN 1 course_v1
HUMAN RED|BLUE
DIFFICULTY Easy|Normal|Hard
TURN RED|BLUE
PHASE NeedRoll|NeedMove|Finished
DICE 0..6
WINNER NONE|RED|BLUE
SELECTED 0..6
BOARD
<5 行，每行 5 个 -6..6 整数>
```

### 5.2 接口与内部辅助函数

| 函数签名 | 传参规则 | 实现效果与返回值语义 |
| --- | --- | --- |
| `bool readSaveHeader(std::istream& input)` | 已打开的输入流 `input` | 读取首行，严格解析 3 个空白分隔令牌（`magic == "EINSTEIN"`、`version == "1"`、`rules == "course_v1"`，无多余令牌），仅消费这一行。合法返回 `true`，否则 `false` |
| `std::optional<std::string> saveSession(const std::filesystem::path& path, const Session& session)` | 目标文件路径（须含有效文件名）与 `session` | 先调内部 `validateSession`；若父目录不存在则自动创建；在同目录新建唯一临时目录 `*.tmp.<idx>/data` 写入全部内容并校验关闭成功，再原子 `std::filesystem::rename` 覆盖目标并清理临时目录。成功返回 `std::nullopt`，失败返回错误信息且不损坏旧存档 |
| `std::variant<Session, std::string> loadSession(const std::filesystem::path& path)` | 存档路径 `path` | **三步安全读取**：先在临时 `Session` 对象中逐行严格解析头、各字段（通过 `readField`/`parseInt`/`parseColor`/`parseDifficulty`）与 5×5 棋盘（要求文件末尾无多余数据），再调 `validateSession` 核验语义一致性（同色编号唯一、终局与棋盘胜负一致、`NeedRoll`/`NeedMove` 与 `dice`/`selectedPiece` 一致、`selectedPiece` 必须匹配当前骰子候选等）。全部通过返回 `Session`，否则返回错误字符串 |
| 内部 `saveColorName` / `parseDifficulty` / `validateSession` | `storage.cpp` 匿名命名空间 | 分别负责存档专用的 `"RED"`/`"BLUE"` 输出、`Easy`/`Normal`/`Hard` 精确解析，以及保存和加载共用的全量状态一致性校验 |

---

## 六、局面评估模块（`include/einstein/evaluation.h` & `src/ai/evaluation.cpp`）

对应文件：[include/einstein/evaluation.h](../include/einstein/evaluation.h)、[src/ai/evaluation.cpp](../src/ai/evaluation.cpp)

| 符号 / 函数签名 | 传参规则 | 实现效果与返回值语义 |
| --- | --- | --- |
| `int distanceToGoal(Position position, Color color)` | `position` 为 `0..4` 坐标；`color` 指定目标角（红 `[4,4]` / 蓝 `[0,0]`） | 返回到己方获胜角点的切比雪夫几何距离 `max(std::abs(goal - x), std::abs(goal - y))`（范围 `0..4`） |
| `struct EvaluationFeatures` | 4 个 `double` 字段 | 存储相对评价方的特征差值：`expectedProgress`、`threat`、`winInOne`、`material`（均落入 `[-1, 1]`） |
| `struct EvaluationWeights` | 4 项特征权重 + `scale` | 默认值：`expectedProgress=0.45`, `threat=0.25`, `winInOne=0.30`, `material=0.00`, `scale=1.60` |
| `EvaluationFeatures extractFeatures(const GameState& game, Color perspective)` | `game` 为任意非空局面；`perspective` 为评价视角 | 一次扫描 25 格分别记录双方 1～6 号棋子位置，再对双方各调一次内部 `measureSide`（$O(6)$ 计算各子真实选中概率 $p_i$、一步绝杀骰面数 `canReachInOne`、加权进度 `expectedProgress` 及单子最大威胁 `threat`），返回 `us - them` 差值 |
| `double evaluate(const GameState& game, Color perspective, const EvaluationWeights& weights)` | 若 `game.winner` 已存在则只看胜负；否则按 `weights` 评价 | 终局直接返回 `+1.0`（己胜）或 `-1.0`（己负）；非终局计算 `std::tanh(weights.scale * dot(weights, extractFeatures))`，严格落在 `(-1, +1)` 内 |

---

## 七、AI 搜索与策略模块（`include/einstein/ai.h` & `src/ai/ai.cpp`）

对应文件：[include/einstein/ai.h](../include/einstein/ai.h)、[src/ai/ai.cpp](../src/ai/ai.cpp)

### 7.1 配置类型与预设生成

| 类型 / 函数 | 说明与字段 / 返回值语义 |
| --- | --- |
| `enum class AiStrategy` | `RandomLegal`、`Greedy`、`Expectiminimax`、`IterativeExpectiminimax` |
| `struct SearchBudget` | `maxDepth = 8`、`maxNodes = 0`（0 表示不限节点）、`timeLimit = 300ms`（0ms 表示不限时） |
| `struct AiConfig` | `strategy`、`weights`、`noise = 0.0`、`budget` |
| `struct HardSearchResult` | `move`（决策结果）、`completedDepth`（完整完成的最大深度）、`nodes`（访问节点数）、`budgetExhausted`（是否因节点或时间中止） |
| `AiConfig makeAiConfig(Difficulty difficulty)` | `Easy` → `Greedy`；`Normal` → `Expectiminimax`（无噪声）；`Hard` → `IterativeExpectiminimax`（`maxDepth=8, timeLimit=300ms`） |
| `AiConfig makeBotzoneAiConfig()` | 返回 Botzone 专用 `Hard` 配置：`IterativeExpectiminimax`、`maxDepth=10`、`maxNodes=0`、`timeLimit=600ms`（在平台 1s/256MB、首回合 2s 限制下留出约 400ms 安全余量） |
| `Layout chooseAiLayout(Difficulty difficulty, std::mt19937& engine)` | `Easy` / `Normal` 调用 `sampleLayout(engine)` 随机布阵；`Hard` 当前返回 `orderedLayout` 占位（待阶段 4 筛选优势布阵池后替换） |
| `using AiConfigResult` | `std::variant<AiConfig, std::string>`，承载加载成功配置或错误说明 |
| `AiConfigResult loadAiConfig(const std::string& path)` | 严格解析 12 个必需键（支持 `#` 注释与空行、裁剪首尾空白，用 `classic` 区域设置与 `from_chars` 校验），拒绝缺失/重复/未知键、`rule_version != "course_v1"`、`feature_version != 2`、`scale <= 0`、`noise < 0` 与越界/负数预算；成功返回 `AiConfig`，失败返回带文件行号的可读错误 |
| `std::optional<std::string> saveAiConfig(const std::string& path, const AiConfig& config)` | 写入前校验策略枚举、有限权重、`scale > 0`、非负有限 `noise` 与非负预算；按 `max_digits10` 与 `classic` 区域设置写出 12 行配置文件；校验失败时不打开/不覆盖目标文件，成功返回 `std::nullopt` |
| `std::optional<std::string> normalizeWeights(EvaluationWeights& weights)` | 按 $\sum \lvert w_k \rvert$ 原地归一化四项权重（保留各自正负号与 `scale`）；若出现非有限值或四项全零则返回错误并保持入参原样 |

### 7.2 决策与搜索函数

| 函数签名 | 传参规则 | 实现效果与返回值语义 |
| --- | --- | --- |
| `chooseRandomMove(legalMoves, engine)` | 候选走法表 `legalMoves` 与独立引擎 `engine` | 列表为空返回 `std::nullopt`；否则均匀随机返回其中一个 `Move` |
| `chooseRandomLegalMove(game, engine)` | 当前状态 `game` 与 `engine` | 调 `generateLegalMoves(game)` 后转发给 `chooseRandomMove` |
| `chooseGreedyMove(game, weights, engine)` | `game` 需处于可行动状态 | 1-ply 试走每个合法步调 `evaluate(child, game.turn, weights)`；唯一步直接返回；多步在 `1e-6` 容差内用 `engine` 打破平局 |
| `chooseNormalMove(game, config, engine)` | `config.weights` 与可选 `config.noise` | 唯一合法步或一步立即获胜步直接短路返回；否则调内部 `scoreAfterRootMove`（利用 `groupEquivalentDice` 合并等价骰面，对每种骰面取对手最小化估值并按 `count / 6.0` 求期望）；若 `config.noise > 0` 仅对 `score > -0.99` 的步叠加 `[-noise, +noise]` 并限幅至 `[-0.985, 0.985]`（防噪声选中必败步）；最后 `1e-6` 同分随机取一 |
| `searchHardMove(game, config, engine)` | `config.budget` 控制深度、节点数与 `steady_clock` 截止时间 | 先设 `answer.move = legal.front()` 保底，一步获胜直接返回；随后 `depth = 1 .. maxDepth` 迭代加深调内部 `searchValue`（依次执行 `enterNode` 预算检查、终局/`remainingMoves==0` 评估、`NeedRoll` 等价骰面加权平均、`NeedMove` 的 max/min 递归）；若某层中 `budgetExhausted` 返回 `std::nullopt`，立即丢弃该未完成层，保留上一完整层的 `answer.move` 与 `completedDepth` |
| `chooseMove(game, config, engine)` | 统一决策入口 | 按 `config.strategy` 分发到上述四种算法；无效枚举返回 `std::nullopt` |

---

## 八、本地终端交互模块（`console_ui.h`、`console_ui.cpp`、`cli_main.cpp`）

对应文件：[include/einstein/console_ui.h](../include/einstein/console_ui.h)、[src/ui/console_ui.cpp](../src/ui/console_ui.cpp)、[apps/cli_main.cpp](../apps/cli_main.cpp)

1. **枚举**：`MenuAction`（`NewGame`, `ContinueGame`, `SaveGame`, `LoadGame`, `Help`, `Quit`）与 `PlayExit`（`BackToMenu`, `QuitProgram`）。
2. **输入解析与交互辅助**：
   - `renderBoard(output, board)`：打印带 1-based `x`/`y` 标尺及 `R1..R6` / `B1..B6` / `.` 的 5×5 棋盘网格。
   - `promptMainMenu(input, output)`：循环读取主菜单选择（`1..6`，支持别名 `"save"`/`"quit"`），流结束返回 `std::nullopt`。
   - `promptHumanColor(input, output)`：返回 `std::variant<Color, PlayExit>`，支持 `"1"`/`"2"`/`"menu"`/`"quit"`/EOF。
   - `promptDifficulty(input, output)`：返回 `std::variant<Difficulty, PlayExit>`，支持 `"1"`(`Easy`)、`"2"` 或空行回车(`Normal`)、`"3"`(`Hard`)、`"menu"`、`"quit"`/EOF。
   - `promptLayout(input, output, color, nextLayout)`：显示对应阵营 1-based 起始坐标顺序，支持 6 个不重复数字、`"default"`、`"random"`（调用 `nextLayout`）、`"menu"`、`"quit"`/EOF。
   - `showTurn(output, session)` / `printHelp(output)`：分别打印当前行动方、颜色与难度，以及含难度与 `menu/save/quit` 的完整规则帮助。
   - `promptPieceNumber(input, output, candidates, onSave)`：在多候选时让玩家选子，支持 `"save"` 回调即时存盘、`"menu"`、`"quit"`/EOF。
   - `parseMove(line)`：严格解析 4 个 `1..5` 数字，转换为 0-based `Move`；缺少/多余 token、含非数字后缀或超范围均返回错误文本。
3. **主流程控制**：
   - `playSession(input, output, session, nextRoll, savePath, chooseAiMove)`：在 `while (true)` 循环内反复重读 `*session.game`（避免引用失效）；若已终局则播报胜者并返回菜单；若为电脑回合则调用 `playAiTurn` 并输出候选、骰子、棋子、1-based 起终点坐标和吃子；若为人类回合则 `rollIfNeeded` → 选子 → 解析走法（校验所选起点是否匹配已选 `selectedPiece`）→ `submitHumanMove`，支持随时 `menu` 暂停、`save` 存盘、`quit`/EOF 退出。
   - `runConsole(input, output, session, nextRoll, savePath, nextLayout, chooseAiMove)`：管理主菜单循环；新局调用 `promptHumanColor` → `promptDifficulty` → `promptLayout` → `nextLayout()`（AI 布阵）→ `startNewGame`，中途返回菜单不破坏旧对局，开局打印电脑布局、双方阵营、先手方（`Red (You/AI)`）与难度；`LoadGame` 加载并回显难度后直接进入 `playSession`。
   - `cli_main.cpp::main()`：实例化 `Session` 及三个独立的 `std::mt19937`（`diceEngine`、`layoutEngine`、`aiEngine`），绑定默认存档路径 `"saves/game.txt"` 与 `makeAiConfig` + `chooseMove` 启动 `runConsole`。

---

## 九、Botzone 适配与脚本工具（`adapters/botzone/`、`scripts/`）

对应文件：[adapters/botzone/protocol.h](../adapters/botzone/protocol.h)、[adapters/botzone/protocol.cpp](../adapters/botzone/protocol.cpp)、[adapters/botzone/main.cpp](../adapters/botzone/main.cpp)、[scripts/judger_match.py](../scripts/judger_match.py)、[scripts/bundle_botzone.py](../scripts/bundle_botzone.py)

1. **`int handleRequest(std::istream& input, std::ostream& output, std::ostream& errors)`**
   - 传参：输入流（读一行 JSON）、输出流（只允许写一行紧凑 JSON 响应）、错误流（诊断日志）。
   - 核心实现与辅助函数：
     - `parseJsonObject` / `writeCompactJson`：线上线下统一使用 `Json::CharReaderBuilder`（禁止尾随多余内容）与 `Json::StreamWriterBuilder`（`indentation=""` 输出紧凑单行 JSON），仅在头文件包含处按 `_BOTZONE_ONLINE` / `__has_include("jsoncpp/json.h")` 选择 `"jsoncpp/json.h"` 或 `<json/json.h>`；
     - **双模式解包**：若顶层存在 `requests`（标准 Botzone 包装格式），校验非空数组并提取最后一个元素（支持 JSON 对象或 JSON 字符串）作当前请求，最终输出包一层 `{"response": ...}`；否则按课程直传格式直接输出；
     - `validateLayoutRequest`：严格校验 `color`（整数 `0`/`1`，由 `readJsonInt` 排除布尔/字符串）与 6 格 `region` 顺序，调用 `chooseAiLayout(Difficulty::Hard, layoutEngine)` 输出 `"layout"`；
     - `decodeMoveRequest`：校验 `color`、`dice ∈ [1,6]`、`5×5` 整数棋盘（`[-6,6]` 且同色编号不重复、当前方有子），还原 `NeedMove` 状态的 `GameState`；
     - `selectSafeBotzoneMove`：先取 `legal.front()` 作 `fallback`，再调 `chooseMove(..., makeBotzoneAiConfig(), aiEngine)` 并以 `validateMove` 二次复核，任何异常或超时均回退到合法步并写诊断信息至 `errors`；
     - 编码响应 `{"x0": from.y, "y0": from.x, "x1": to.y, "y1": to.x}` 后立即 `output.flush()`。返回 `0` 表示成功，`1` 表示请求非法或输出失败（此时 `output` 保持为空）。
2. **`scripts/judger_match.py`**：本地裁判驱动器，支持 `--check` 确定性用例校验与 `--games N` 批量自博弈（常规回合超时默认 `1.0s`，首回合自动 `2x` 即 `2.0s`），保存每盘重放日志与 `summary.json`。
3. **`scripts/bundle_botzone.py`**：按依赖顺序合并 10 个核心源文件、剥离局部 `#pragma once` 与工程内 `#include` 并保留 `#line` 指令，一键生成单文件 `build/bot/botzone_submit.cpp`。

---

## 十、离线训练底座模块（`simulation.h/.cpp`、`training_cli.h`、`arena_main.cpp`、`tune_main.cpp`）

对应文件：[include/einstein/simulation.h](../include/einstein/simulation.h)、[src/training/simulation.cpp](../src/training/simulation.cpp)、[apps/training_cli.h](../apps/training_cli.h)、[apps/arena_main.cpp](../apps/arena_main.cpp)、[apps/tune_main.cpp](../apps/tune_main.cpp)、[configs/ai_default.txt](../configs/ai_default.txt)

### 10.1 模拟与配对统计核心（`einstein_sim`）

1. **核心结构体**：
   - `Scenario`：`id`（字符串标识）、`redLayout`、`blueLayout`、`std::array<int, 100> diceRolls`、`std::uint32_t strategySeed`；
   - `DecisionSample`：记录单步决策者 `mover`、耗时 `elapsedMs`（ms）以及 `Hard` 专属指标（`completedDepth`、`nodes`、`budgetExhausted`）；
   - `GameReport`：`winner` 与按着数顺序排列的 `decisions`；`PairReport`：`scenarioId`、`candidateAsRed`、`candidateAsBlue` 与配对得分 `score ∈ {0.0, 0.5, 1.0}`；
   - `SideStats`：`decisions`、毫秒耗时分布（`meanMs`、`p50Ms`、`p95Ms`、`p99Ms`、`maxMs`）与 `Hard` 统计（`hardDecisions`、`totalNodes`、`exhaustedCount`、`meanDepth`、`minDepth`）；
   - `MatchReport`：`pairs`、综合胜率 `winRate`、标准误 `standardError` 与 95% 置信区间 `[ciLow, ciHigh]`（配对数 `<= 1` 时为空）、`winRateAsRed` / `winRateAsBlue`、`meanPlies` 及双侧 `candidateStats` / `opponentStats`。
2. **接口函数规则与实现**：

| 函数签名 | 传参规则 | 实现效果与返回值语义 |
| --- | --- | --- |
| `Scenario makeScenario(id, layoutSeed, diceSeed, strategySeed)` | 唯一 `id` 与三个独立 32 位无符号种子 | 以 `std::mt19937(layoutSeed)` 依次调 `sampleLayout` 生成红/蓝开局，再以 `std::mt19937(diceSeed)` 生成 100 步 `[1,6]` 骰序列，写入 `strategySeed`（实现三流隔离） |
| `ScenarioListResult loadScenarioFile(const std::string& path)` | 场景种子文件路径（每行 3 列空白分隔无符号整数） | 忽略空行与 `#` 注释；用 `std::from_chars` 严格校验 `layout_seed dice_seed strategy_seed`（拒绝负数、越界及第 4 列）；以 `"layout-dice-strategy"` 生成 `id` 并用 `seenIds` 去重；空文件报错 |
| `GameReportResult playGame(scenario, redConfig, blueConfig)` | 单个确定性场景与红/蓝双方 `AiConfig` | 先以 `initializeBoard` 建盘并初始化 `std::mt19937(scenario.strategySeed)`；按 `ply = 0..99` 依次取出预生成骰点置 `NeedMove`，按策略调 `searchHardMove`（采样深度/节点）或 `chooseMove`，用 `steady_clock` 计毫秒并调 `applyMove` 校验提交；任何非法步、越界骰或耗尽 100 步未终局立即返回带场景与着数上下文的错误信息 |
| `MatchReportResult runPairedMatches(scenarios, candidate, opponent, gameCount)` | 场景池、候选配置、对手配置、总盘数 `gameCount` | 校验 `gameCount` 为正偶数且 `pairCount = gameCount / 2 <= scenarios.size()`；对前 `pairCount` 个场景分别跑 `(candidate 红 vs opponent 蓝)` 与 `(opponent 红 vs candidate 蓝)` 两盘，以配对得分算总体/红/蓝胜率与平均步数，`pairCount > 1` 时计算配对样本标准误 `SE` 及 `winRate ± 1.96 * SE`，并调用内部 `summarizeSide` 计算双侧耗时分位数（第 $\lceil p\cdot M \rceil - 1$ 项）与 `Hard` 搜索统计 |

### 10.2 命令行底座、配置基线与阶段 2 待扩充部分

1. **[apps/training_cli.h](../apps/training_cli.h)**（`einstein::training_cli`）：提供统一命令行与展示辅助，包括 `parseOptions`（严格成对解析必需选项、拒绝未知/重复/空值及 `--` 前缀误作值）、`parseGameCount`（校验正偶数）、`valueOrThrow`（展开 `variant` 错误并抛 `std::runtime_error`）、`prepareOutput`（自动创建输出父目录）与 `printSummary` / `printSideStats`。
2. **[apps/arena_main.cpp](../apps/arena_main.cpp)**（可执行文件 `einstein_arena`）：接收 `--candidate`、`--opponent`、`--suite`、`--games`、`--output`，加载双方配置与场景文件执行 `runPairedMatches`，调用内部 `writeArenaCsv` 写出 6 列 CSV（`scenario_id,candidate_color,winner,plies,candidate_win,pair_score`）并向标准输出打印汇总报告。
3. **[apps/tune_main.cpp](../apps/tune_main.cpp)**（可执行文件 `einstein_tune`）：接收 `--initial`、`--opponent`、`--train-suite`、`--validation-suite`、`--train-games`、`--val-games`、`--output`；先校验 `train` 与 `validation` 的场景 ID **零重叠**，当前底座实现为在两套场景上分别评估 `--initial`、打印两份汇总并通过 `saveAiConfig` 写回 `--output`；**阶段 2 候选网格粗筛与 `±0.10` / `scale` 局部细化搜索循环尚待后续接入**。
4. **基线配置与场景集**：[configs/](../configs/ai_default.txt) 下已齐备 5 份 12 键配置（`ai_default.txt`、`ai_random.txt`、`ai_easy.txt`、`ai_normal_baseline.txt`、`ai_hard_baseline.txt`）；[configs/experiments/](../configs/experiments/train.txt) 中的 `train.txt`、`validation.txt`、`test.txt` 分别固定 300、500、1,000 组场景，种子区间见 [training_plan.md](training_plan.md)。
