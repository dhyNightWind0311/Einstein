# 已有玩家操作、对局控制与存读档模块改造清单

本文依据 [outline.md](../outline.md)、[rules.docx](../rules.docx) 与 [einstein.pdf](../einstein.pdf)，整理现有**玩家交互、对局控制、存档/读档及受影响单元测试**需要修改的文件、函数签名和实现细节，作为后续编码落地的直接清单。

---

## 一、数据结构：`include/einstein/types.h`

对应文件：[include/einstein/types.h](../include/einstein/types.h)

1. **新增难度枚举 `Difficulty`**（置于 `Color`、`Phase` 之后）：
   ```cpp
   enum class Difficulty { Easy, Normal, Hard };
   ```
2. **扩展 `Session` 结构体**（当前第 38–42 行）：
   - 增加字段 `Difficulty difficulty = Difficulty::Normal;`。
   - 保持默认初始值为 `Difficulty::Normal`，确保现有聚合初始化代码兼容，并支持暂停/读档期间持久化当前局的难度设置。
3. **补充值比较运算符（可选但推荐）**：
   - 为 `Position`、`Move` 添加 `operator==` / `operator!=`，便于后续 AI 决策与测试直接比较走法。

---

## 二、对局控制：`include/einstein/game_controller.h` & `src/app/game_controller.cpp`

对应文件：[include/einstein/game_controller.h](../include/einstein/game_controller.h)、[src/app/game_controller.cpp](../src/app/game_controller.cpp)

1. **扩展 `startNewGame`**（当前第 6–13 行）：
   - 函数签名增加带默认值的难度参数，避免破坏既有测试调用：
     ```cpp
     bool startNewGame(Session& session,
                       Color human,
                       const Layout& red,
                       const Layout& blue,
                       Difficulty difficulty = Difficulty::Normal);
     ```
   - 实现细节：仅在 `initializeBoard(red, blue)` 成功时替换 `session`，写入 `session = Session{game, human, difficulty, std::nullopt}`（具体顺序与 `Session` 字段定义保持一致）；若布阵校验失败返回 `false`，必须完整保留原 `session`（包括原有的 `difficulty` 和对局进度）。

2. **新增电脑回合提交入口 `playAiTurn`**：
   - **现状缺口**：目前仅实现了 `submitHumanMove`（第 28–42 行），尚未实现电脑走棋控制逻辑。
   - **关键设计细节**：`rules.cpp` 中的 `applyMove` 在成功落子后会**清空 `next.dice`**（[rules.cpp#L119](../src/core/rules.cpp#L119)）；但 [rules.docx](../rules.docx) 第 1.6 节和 [outline.md §4.3](../outline.md#L338) 要求在电脑走棋后向玩家回显**骰子点数、移动的棋子、起终点坐标和吃子信息**。因此 `playAiTurn` 不应仅返回 `AppliedMove`，而应返回包含回显所需的完整结果结构体：
     ```cpp
     struct AiTurnApplied {
         int dice;
         Piece movedPiece;
         Move move;
         AppliedMove applied;
     };
     using AiTurnResult = std::variant<AiTurnApplied, std::string>;
     ```
   - **执行流程**：
     1. 校验 `!session.game`、`session.game->phase == Phase::Finished`、`session.game->turn == session.human`，不合法时返回可读错误；
     2. 调用 `rollIfNeeded(session, nextRoll)` 获取本回合骰子（兼容先掷骰未走棋直接存档再读档的场景，绝不重掷）；
     3. 记录当前棋盘与待移棋子，依据 `makeAiConfig(session.difficulty)` 调用 `chooseMove(*session.game, config, aiEngine)`；
     4. 调用 `applyMove(*session.game, *chosenMove)` 更新 `session.game = applied.next`，清空 `session.selectedPiece`，并返回 `AiTurnApplied`。

---

## 三、玩家交互与终端入口：`console_ui.h` / `console_ui.cpp` / `cli_main.cpp`

对应文件：[include/einstein/console_ui.h](../include/einstein/console_ui.h)、[src/ui/console_ui.cpp](../src/ui/console_ui.cpp)、[apps/cli_main.cpp](../apps/cli_main.cpp)

1. **`promptHumanColor`**（[console_ui.cpp#L78-L89](../src/ui/console_ui.cpp#L78-L89)）：
   - **现状**：返回 `std::optional<Color>`，仅接受 `"1"`/`"2"`，无法在中途输入 `menu` 返回主菜单或输入 `quit` 退出。
   - **修改**：返回类型改为 `std::variant<Color, PlayExit>`（与 `promptLayout` 风格统一），接受：
     - `"1"` → `Color::Red`
     - `"2"` → `Color::Blue`
     - `"menu"` → `PlayExit::BackToMenu`（保留原会话）
     - `"quit"` 或输入流结束（EOF） → `PlayExit::QuitProgram`
     - 其他输入提示错误并重试。

2. **新增 `promptDifficulty`**：
   - 在 `console_ui.h` 声明并在 `console_ui.cpp` 实现：
     ```cpp
     std::variant<Difficulty, PlayExit> promptDifficulty(std::istream& input, std::ostream& output);
     ```
   - **交互规则**（按 [outline.md §4.3](../outline.md#L332-L338)）：
     - 展示三档选项：`1. Easy`（简单贪心）、`2. Normal`（浅层搜索，推荐，默认约 55 开）、`3. Hard`（竞赛级深度搜索）；
     - `"1"` → `Difficulty::Easy`；
     - `"2"` 或空行 `""`（直接回车）→ `Difficulty::Normal`；
     - `"3"` → `Difficulty::Hard`；
     - `"menu"` → `PlayExit::BackToMenu`（保留原会话）；
     - `"quit"` 或 EOF → `PlayExit::QuitProgram`；
     - 其他无效输入给出明确提示并重试。

3. **`showTurn`**（[console_ui.cpp#L119-L128](../src/ui/console_ui.cpp#L119-L128)）：
   - 参数可改为 `const Session& session`（`move_tests.cpp` 未直接调用 `showTurn`，改 `const` 不破坏现有测试）。
   - 在回合信息中一并展示当前难度，例如：`Your turn (Red) | Difficulty: Normal`。

4. **`printHelp`**（[console_ui.cpp#L211-L226](../src/ui/console_ui.cpp#L211-L226)）：
   - 补充三档难度的简明说明（`Easy` / `Normal` / `Hard`），便于玩家在菜单查看帮助时了解区别。
   - 补全对局中可用命令说明：当前第 223 行仅提示 `menu` 和 `quit`，漏掉了已实现的 `save` 命令，需补写 `menu / save / quit`。

5. **`runConsole`**（[console_ui.cpp#L331-L400](../src/ui/console_ui.cpp#L331-L400)）与 **`cli_main.cpp`**（[apps/cli_main.cpp#L10-L22](../apps/cli_main.cpp#L10-L22)）：
   - **`NewGame` 分支**（第 337–363 行）：
     - 开局顺序调整为：`promptHumanColor` → `promptDifficulty` → `promptLayout` → `startNewGame(..., difficulty)`；
     - 三步中任意一步返回 `PlayExit::BackToMenu` 时直接 `continue` 回主菜单（不得覆盖或销毁原有 `session`），返回 `PlayExit::QuitProgram` 时直接 `return 0`；
     - **取消电脑固定顺序布阵**：当前第 348–349 行与第 356 行将 AI 布阵写死为 `orderedLayout`（`1 2 3 4 5 6`）。应改为通过 AI 布阵回调或 `chooseAiLayout(difficulty, layoutEngine)` 生成；开局摘要显示双方阵营及所选难度，首回合通过现有行动提示显示红方由玩家或 AI 执掌；
     - 为保证测试可控性，建议让 `runConsole` 支持注入电脑布阵和 AI 决策所需的随机流/回调（提供默认实现或重载，方便 `move_tests.cpp` 做确定性注入）。
   - **`LoadGame` 分支**（第 379–388 行）：
     - 读档成功后补充显示恢复的难度信息，例如 `Game loaded from <path> (Difficulty: Hard)`。
   - **`cli_main.cpp` 独立随机引擎**：
     - 遵循 [outline.md §3.1](../outline.md#L177) 规定，在 `main()` 中除 `diceEngine` 和 `layoutEngine` 外，新增独立的 `aiEngine`（用于 AI 打破平局与 `Normal` 校准噪声），绝不消耗真实对局的骰子随机流。

6. **`playSession`**（[console_ui.cpp#L228-L329](../src/ui/console_ui.cpp#L228-L329)）：
   - **现状**：仅执行人员单步，遇电脑回合直接提示 `"Computer move is not available yet. Returning to menu."` 并返回菜单（第 248–251、323–328 行）。
   - **改为连续人机对弈主循环**：
     - 外层用 `while (true)` 交替推进人类回合与电脑回合，直到 `Phase::Finished`、输入 `menu`、`quit` 或遇到 EOF；
     - **修复悬空/陈旧引用隐患**：当前第 238 行在函数入口绑定了 `const GameState& game = *session.game;`，一旦改成多回合循环，`submitHumanMove` 和 `playAiTurn` 都会覆盖 `session.game`（若内含重新赋值或可选值切换，容易读到旧状态）。每轮循环内部必须重新读取 `session.game`，并在提交落子后通过 `session.game` 判断胜负与下一行动方；
     - **电脑回合处理分支**：
       - 调用 `playAiTurn`；
       - 按 [rules.docx](../rules.docx) 第 1.6 节回显：**骰子点数、移动棋子（如 `R2`）、1-based 起终点坐标 `(x1,y1) -> (x2,y2)`、吃子提示（如 `Captured B4`）及更新后棋盘**；
       - 若分出胜负则播报获胜方并返回菜单，否则继续进入下一回合（支持红方 AI 先手直接落子后再轮到蓝方玩家，或玩家落子后自动触发 AI 回应）。

---

## 四、存档与读档：`src/io/storage.cpp`

对应文件：[include/einstein/storage.h](../include/einstein/storage.h)（接口无需改动）、[src/io/storage.cpp](../src/io/storage.cpp)

1. **保持 `EINSTEIN 1 course_v1` 存档格式并加入 `DIFFICULTY` 字段**：
   - 不升级版本号，也不保留旧版无 `DIFFICULTY` 兼容分支；直接在 `HUMAN` 与 `TURN` 之间新增一行 `DIFFICULTY`：
     ```text
     EINSTEIN 1 course_v1
     HUMAN RED
     DIFFICULTY Normal
     TURN RED
     PHASE NeedMove
     DICE 4
     WINNER NONE
     SELECTED 5
     BOARD
     1 2 3 0 0
     ...
     ```
   - `readSaveHeader`（[storage.cpp#L139-L148](../src/io/storage.cpp#L139-L148)）保持不变，继续只校验 `EINSTEIN 1 course_v1`。

2. **新增内部辅助函数**：
   - `std::string_view difficultyName(Difficulty difficulty)`：映射 `"Easy"` / `"Normal"` / `"Hard"`。
   - `std::optional<Difficulty> parseDifficulty(const std::string& text)`：仅接受 `"Easy"`、`"Normal"`、`"Hard"`，其余返回 `std::nullopt`。

3. **`writeSession`**（[storage.cpp#L79-L112](../src/io/storage.cpp#L79-L112)）：
   - 保持首行 `"EINSTEIN 1 course_v1\n"`；
   - 在 `HUMAN ...` 之后输出 `"DIFFICULTY " << difficultyName(session.difficulty) << '\n'`。

4. **`loadSession`**（[storage.cpp#L210-L306](../src/io/storage.cpp#L210-L306)）：
   - 继续使用 `if (!readSaveHeader(input))`（顺手修正第 216 行拼写错误：`"Invalid save header of version."` → `"Invalid save header or version."`）；
   - 读取 `HUMAN` 字段之后，直接通过 `readField(input, "DIFFICULTY", value)` 读取并用 `parseDifficulty(value)` 校验，写入 `loaded.difficulty`；
   - 若缺失 `DIFFICULTY` 或值非 `Easy|Normal|Hard`，立即返回错误（如 `"Expected DIFFICULTY field."` / `"Invalid DIFFICULTY value."`），绝不覆盖原对局。

5. **`validateSession`**（[storage.cpp#L17-L77](../src/io/storage.cpp#L17-L77)）：
   - 增加难度合法性守卫（确保 `session.difficulty` 为合法枚举值）。其余棋盘编号唯一性、终局标记一致性、`NeedRoll`/`NeedMove` 与 `dice`/`selectedPiece` 一致性检查均已完整，保持不变。

---

## 五、受影响的现有测试与新增测试清单

以下测试代码因接口或交互流程变化必须同步调整：

1. **[tests/storage_tests.cpp](../tests/storage_tests.cpp)**（**无需改原有头部断言，仅需补充功能用例**）：
   - 现有 `readSaveHeader` 测试（含拒绝 `"EINSTEIN 2 course_v1"`）保持有效，无需修改；
   - 建议补充完整往返读写与坏档测试：分别保存并读取 `Easy`/`Normal`/`Hard` 存档验证 `difficulty` 正确还原；构造缺失 `DIFFICULTY` 或 `DIFFICULTY Extreme` 的坏档验证读取失败且原会话不被破坏。

2. **[tests/move_tests.cpp](../tests/move_tests.cpp)**（**必改**）：
   - **输入序列适配**：在 `NewGame` 选色后新增了 `promptDifficulty`，以下用例的输入流需在选色数字和布阵字符串之间插入难度选择（如 `2\n` 或 `\n`）：
     - `testMenu()`（第 62 行）
     - `testLayoutFromMenu()`（第 112 行）——同时第 125、127 行原断言电脑布阵必为 `orderedLayout`，接入 AI 布阵后需通过测试注入确定性布局回调或按回调结果校验；
     - `testCancelNewLayout()`（第 138 行，包含两次开局流）。
   - **连续人机回合断言更新**：`playSession` 接入电脑自动走棋后，`testMenu()`（第 69 行）与 `testPausedSelection()`（第 206–212 行）在玩家走完一步后会继续推进电脑回合，不再停在 `turn == Color::Blue` 退回菜单，需相应更新输入脚本与状态断言（确保单步回调次数与棋盘状态依然精确可验证）。
   - **新增测试函数**：
     - `testDifficultyPrompt()`：覆盖 `"1"`、`"2"`、空行回车默认 `Normal`、`"3"`、非法输入重试、`"menu"`、`"quit"`、EOF；
     - `testCancelDuringNewGame()`：覆盖在选色或选难度阶段输入 `menu` 时保留原本已暂停的对局（含原 `difficulty` 与 `selectedPiece`）。

3. **[tests/controller_tests.cpp](../tests/controller_tests.cpp)**（**补充扩展**）：
   - 已有 `startNewGame` 调用因默认值 `Difficulty::Normal` 可直接兼容；
   - 补充测试：显式传入 `Difficulty::Easy` / `Hard` 的开局、非法布阵导致 `startNewGame` 失败时保留原 `session.difficulty`，以及新增的 `playAiTurn` 合法落子/不重掷/非 AI 回合拒绝测试。

---

## 六、确认无需修改的已有模块

- **[src/core/rules.cpp](../src/core/rules.cpp)**：已有的 `sampleLayout`、`initializeBoard`、`getSelectablePieces`、`validateMove`、`checkWinner`、`applyMove` 全部符合规则与架构约定，无需修改（后续仅需**新增** `generateLegalMoves`）。
- **[src/app/dice.cpp](../src/app/dice.cpp)**：`rollDice` 无需修改。
- **[src/io/storage.cpp](../src/io/storage.cpp)** 中的 `readSaveHeader`（[storage.cpp#L139-L148](../src/io/storage.cpp#L139-L148)）以及 [include/einstein/storage.h](../include/einstein/storage.h) 均无需修改。
- **[src/ui/console_ui.cpp](../src/ui/console_ui.cpp)** 中的底层辅助函数：`parseLayout`、`renderBoard`、`promptLayout`、`promptPieceNumber`、`parseMove`、`promptMainMenu` 均无需大改。

---

## 七、建议落地顺序

1. **第一批（数据、交互入口与存读档）**：
   - 修改 `types.h` → `storage.cpp` → `game_controller.h/.cpp`（`startNewGame`）→ `console_ui.h/.cpp`（`promptHumanColor`、`promptDifficulty`、`showTurn`、`printHelp`、`runConsole` 开局与读档提示）→ 补充 `storage_tests.cpp`、`controller_tests.cpp` 并更新 `move_tests.cpp` 中的开局流测试后跑通 CTest。
2. **第二批（AI 算法与连续人机对弈打通）**：
   - 在 `rules.h/.cpp` 实现 `generateLegalMoves` → 在 `evaluation.h/.cpp` 与 `ai.h/.cpp` 实现三档策略与 AI 布阵 → 在 `game_controller` 实现 `playAiTurn` → 改造 `playSession` 为连续人机循环并适配 `cli_main.cpp` → 补齐 `ai_tests.cpp` 与 `move_tests.cpp` 全套集成测试并编译运行验证。
