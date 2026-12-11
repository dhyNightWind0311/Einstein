# 测试用例与验收清单

本文详细记录项目当前已经实现的全部自动化测试代码，包括构建运行方式、各测试文件覆盖的测试函数、构造的输入局面及预期断言。后续训练与平台上线前的新增测试规范见 [outline.md](../outline.md#62-自动化测试与构建命令)。

---

## 一、测试体系总览与运行命令

### 1.1 已注册的 9 个 CTest 测试套

| CTest 名称 | 测试源码 | 链接依赖 / 构建条件 | 覆盖范围 |
| --- | --- | --- | --- |
| `env_check` | [tests/env_check.cpp](../tests/env_check.cpp) | `einstein_options`（默认启用） | 验证 C++17 与 `<optional>` 编译运行 |
| `rules` | [tests/rules_tests.cpp](../tests/rules_tests.cpp) | `einstein_app`（默认启用） | 随机布阵、初始建盘、选子规则、`generateLegalMoves` 穷举等价 |
| `controller` | [tests/controller_tests.cpp](../tests/controller_tests.cpp) | `einstein_app`（默认启用） | `startNewGame`、`rollIfNeeded`、`playAiTurn` 状态机与 `rollDice` |
| `storage` | [tests/storage_tests.cpp](../tests/storage_tests.cpp) | `einstein_app`（默认启用） | 存档头校验、三档难度往返读写、坏档与非法枚举拒绝 |
| `ai` | [tests/ai_tests.cpp](../tests/ai_tests.cpp) | `einstein_app`（默认启用） | 权重归一化、配置读写、评估特征、三档策略、`Greedy`/`Normal`/`Hard` 选步、预算回退与 `noise` 护栏 |
| `moves` | [tests/move_tests.cpp](../tests/move_tests.cpp) | `einstein_app` + `console_ui.cpp`（默认启用） | 菜单、提示、走法校验、吃子胜负、存档恢复与连续人机交互集成测试 |
| `simulation` | [tests/simulation_tests.cpp](../tests/simulation_tests.cpp) | `einstein_sim`（需 `-DEINSTEIN_BUILD_TRAINING=ON`） | 场景随机流、`runPairedMatches` 配对得分与 SE/95% CI、双侧耗时分位与 `Hard` 统计 |
| `botzone` | [tests/botzone_tests.cpp](../tests/botzone_tests.cpp) | `einstein_botzone_protocol`（需 `-DEINSTEIN_BUILD_BOTZONE=ON`） | 两阶段协议、`requests` 包装格式、坐标转换与非法请求拒绝 |
| `botzone_judger` | [scripts/judger_match.py](../scripts/judger_match.py) | `judger` + `einstein_botzone` + Python3（需 `-DEINSTEIN_BUILD_BOTZONE=ON`） | 课程裁判联调：布局编号、固定红蓝骰子与非法裁决 |

### 1.2 构建与执行命令

```bash
# 核心 6 项测试（Debug / Release）
cmake -S . -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug --parallel 2
ctest --test-dir build/debug --output-on-failure --no-tests=error

# 含训练模拟（einstein_arena / einstein_tune / simulation 测试）的 7 项测试
cmake -S . -B build/train -G Ninja -DCMAKE_BUILD_TYPE=Release -DEINSTEIN_BUILD_TRAINING=ON -DBUILD_TESTING=ON
cmake --build build/train --parallel 2
ctest --test-dir build/train --output-on-failure --no-tests=error

# 含 Botzone 与裁判联调的 8 项测试
cmake -S . -B build/bot -G Ninja -DCMAKE_BUILD_TYPE=Release -DEINSTEIN_BUILD_BOTZONE=ON -DBUILD_TESTING=ON
cmake --build build/bot --target all judger --parallel 2
ctest --test-dir build/bot --output-on-failure --no-tests=error

# 单独运行某个测试或加跑批量裁判自博弈（常规回合 1s / 首回合 2s）
ctest --test-dir build/bot -R '^ai$' --output-on-failure
python3 scripts/judger_match.py --build-dir build/bot --games 50
```

---

## 二、各测试文件覆盖详情

### 2.1 环境检查：[tests/env_check.cpp](../tests/env_check.cpp)（CTest: `env_check`）

- 构造 `std::optional<int> dice = 6`，向标准输出打印 `"C++17 ready: 6\n"`。
- CMake 通过 `PASS_REGULAR_EXPRESSION "C[+][+]17 ready: 6"` 验证编译器与标准库已正确启用 C++17。

---

### 2.2 棋规核心测试：[tests/rules_tests.cpp](../tests/rules_tests.cpp)（CTest: `rules`）

1. **随机布阵与可复现性（`sampleLayout`）**：
   - 用相同种子 `42` 初始化两个 `std::mt19937`，连续生成 128 次布阵：验证每次均为 1～6 的合法排列、两个同种子引擎输出完全一致，且 128 次中至少出现过非顺序排列（确认确实发生洗牌）。
2. **初始建盘校验（`initializeBoard`）**：
   - 验证合法排列 `{1..6}` 与 `{6..1}` 能正确映射到红方左上 6 格（正值）与蓝方右下 6 格（负值），其余 13 格为 0；
   - 验证含重复编号 `{1,1,3,4,5,6}` 返回 `std::nullopt`。
3. **选子规则（`getSelectablePieces`）**：
   - 在红方仅剩 `{1,3,6}`、蓝方仅剩 `{4}` 的棋盘上测试 8 组用例：
     - 红方骰 `4` → `{3, 6}`（上下均存在）；骰 `2` → `{1, 3}`；骰 `3` → `{3}`（同号必选）；
     - 蓝方骰 `4`/`1`/`6` → 均只返回 `{4}`（仅一侧存在）；
     - 非法骰值 `0`、`7` → `{}`；清除全部蓝子后再骰 `4` → `{}`。
4. **`generateLegalMoves` 与 `validateMove` 穷举等价检查**：
   - 选取“标准开局棋盘”和“含边界棋子的自定义棋盘（红在 `(4,2)`/`(2,4)`/`(1,1)`、蓝在 `(2,0)`/`(0,2)`）”共 **72 种组合**（2 盘 × 2 行动方 × 3 阶段 × 6 骰值 `0,1,2,4,6,7`）；
   - 对每种状态用 `generateLegalMoves` 生成走法列表，并与扫描全盘 `5×5×5×5 = 625` 组 `(from, to)` 调用 `validateMove` 得到的合法集合比对，要求长度、元素完全一致且无重复走法。

---

### 2.3 对局控制器测试：[tests/controller_tests.cpp](../tests/controller_tests.cpp)（CTest: `controller`）

1. **`testAiTurn()`（AI 回合守卫、不重掷与提交）**：
   - 拒绝场景：空会话返回错误文本；轮到人类玩家行动时调用 `playAiTurn` 被拒绝且不触发 `nextRoll` 与 `chooseAiMove` 回调；
   - AI 返回非法走法 `{{-1,0},{2,0}}` 时拒绝提交，但**保留该回合已掷出的骰子 `2`（`Phase::NeedMove`）**，随后合法决策 `{{1,0},{2,0}}` 复用同一骰子（`rolls == 1`）并成功吃掉己方 R3；
   - 校验返回的 `AiTurnApplied`：`dice == 2`、`candidates == {2}`、`movedPiece == R2`、`captured == R3`，会话切换为蓝方 `NeedRoll` 并清空 `dice`；
   - 终局状态（`Phase::Finished`）下再次调用 `playAiTurn` 被安全拒绝。
2. **`startNewGame` 难度与失败回滚**：
   - 验证默认难度为 `Difficulty::Normal`，显式传入 `Difficulty::Hard` 生效；
   - 传入非法空 `Layout{}` 导致失败时，验证原有 `session.game`、`session.human`（`Blue`）和 `session.difficulty`（`Hard`）均保持不被覆盖。
3. **`rollIfNeeded` 与 `rollDice`**：
   - 空会话、终局状态、`0`/`7` 非法回调均返回空且不改变状态；
   - 同一回合连续调用两次 `rollIfNeeded` 只触发一次掷骰回调且返回相同点数；
   - `rollDice` 连续生成 128 次均位于 `[1, 6]`。

---

### 2.4 存读档测试：[tests/storage_tests.cpp](../tests/storage_tests.cpp)（CTest: `storage`）

1. **`testHeaderValidation()`**：
   - 校验 `"EINSTEIN 1 course_v1\nBOARD\n"` 通过 `readSaveHeader` 且只消费首行（下一行 `"BOARD"` 完整保留）；
   - 验证 6 组非法头全部被拒绝：`""`、`"EINSTEIN 2 course_v1"`、`"EINSTEIN 1"`、`"EINSTEIN 1 old"`、`"EINSTEIN 1 course_v1 extra"`、`"EINSTEIN\n1 course_v1"`。
2. **`testDifficultyRoundTripAndErrors()`**：
   - **三档难度往返读写**：分别对 `Easy`、`Normal`、`Hard` 开局并掷骰 `3` 后 `saveSession` → `loadSession`，确认文件内包含大写 `"HUMAN BLUE\n"` 与 `"DIFFICULTY <档位>\n"`，且还原后的 `difficulty`、`human`、`turn`、`phase`、`dice`、`selectedPiece` 与棋盘完全一致；
   - **非法枚举拦截**：将强转的 `static_cast<Difficulty>(99)` 传入 `saveSession`，确认被 `validateSession` 拦截报错；
   - **4 类 `DIFFICULTY` 坏档拒绝**：分别构造缺少 `DIFFICULTY` 行、`DIFFICULTY Extreme`、`DIFFICULTY normal`（大小写错误）、`DIFFICULTY Hard extra`（多余字段），确认 `loadSession` 均返回错误文本。

---

### 2.5 AI 评估与策略测试：[tests/ai_tests.cpp](../tests/ai_tests.cpp)（CTest: `ai`）

1. **`testNormalizeWeights()`**：校验有效权重（含负数 `material`）按 $\sum |w_k|$ 归一化且保留符号与 `scale`；校验四项全零及 `Inf`/`NaN` 返回错误且不篡改原权重。
2. **`testAiConfigFiles()`**：
   - 遍历四种 `AiStrategy` 验证 `saveAiConfig` / `loadAiConfig` 12 键高精度（`max_digits10`）无损往返；
   - 校验保存阶段拒绝负 `noise`、`scale <= 0` / `Inf`、负 `time_limit` 及写入目录路径，且保存失败时不损坏现有文件；
   - 校验加载阶段拒绝缺失/重复/未知键、`max_nodes` 非法值（负数/后缀字符）、错误 `rule_version` / `feature_version` / `strategy` 及 `scale = 0.0 / -1.6 / inf`，并验证支持 `#` 注释、空行与前后空白裁剪；
   - 直接加载并核验仓库 [configs/ai_default.txt](../configs/ai_default.txt) 全部 12 项基准参数。
3. **`testBotzoneAiConfig()`**：校验 `makeBotzoneAiConfig()` 为 `IterativeExpectiminimax`、`maxDepth == 10`、`maxNodes == 0`、`timeLimit == 600ms`。
4. **`testAiLayoutSelection()`**：校验 `Easy`/`Normal` 与同种子 `sampleLayout` 序列一致，`Hard` 返回合法且可用于红蓝双方的排列。
5. **`testEvaluation()`**：在构造局面（红 R3 at `(3,3)`、R6 at `(0,0)`；蓝 B1 at `(4,4)`、B2 at `(4,3)`）下精确核对 `extractFeatures` 的 4 个特征解析值（`expectedProgress = ±0.5`、`threat = ±0.46875`、`winInOne = ±5/6`、`material = 0`）与 `tanh(1.60 * score)`，并检验少子特征差及终局 `±1.0` 优先级。
6. **`testEasyChoices()`**：覆盖红/蓝推进、一步直接进目标角、一步吃掉最后敌子获胜、边界唯一合法走法，以及 `NeedRoll` / `Finished` 状态返回 `std::nullopt`。
7. **`testGreedyTies()`**：调整 `expectedProgress` 权重（`0.0`、`1e-6`、`1e-5`）检验恰好仅在 `1e-6` 容差内时随机打破平局，超出容差只选唯一最优走法。
8. **`testRandomLegalRouting()`**：验证 `chooseMove` 路由至 `AiStrategy::RandomLegal` 与 `chooseRandomLegalMove` 在同种子下输出序列完全一致。
9. **`testNormalLookahead()`**：
   - 对比 `Easy`（1-ply 会盲目斜进 `(2,2)` 送给蓝子吃）与 `Normal`（2-ply 预判对手应手后避开 `(2,2)`，并在右/下两步安全走法间随机选一）；
   - 开启 `noise = 0.08` 时仍必选一步直接获胜走法；将 `noise` 放大到 `0.25` 试验 64 次，验证必败步保护生效、绝不反选送死步 `(2,2)`；同时检查未掷骰与已终局返回空。
10. **`testNormalDiceWeights()`**：在对手剩 `{1, 5}`（6 面合并为大小为 `1, 3, 2` 的三组等价类）局面上，用自编 6 面穷举函数 `sixFaceReference` 验证 `Normal` 的等价骰面加权与 6 面均值完全等价（红蓝双方均通过且唯一最优步不消耗随机流）。
11. **`testHardDepthAndFallback()`**：
    - 在专门设计的深度 1/2/3 最优走法不同的红蓝对称局面上，校验 `searchHardMove` 在深度 1、2、3 分别选出与 6 面穷举一致的最优步；
    - 将 `maxNodes` 设为 `twoLayerNodes - 1` 强行在深度 2 末尾中断，验证 `budgetExhausted == true`、`completedDepth == 1` 且丢弃半截第 2 层、安全退回第 1 层最优解；
    - 将 `maxNodes` 设为 `1` 验证尚未完成任何一层时仍返回合法 `fallback` 走法；校验 Tight budget 下一步必胜短路及终局/未掷骰守卫。
12. **`main()` 其余基线检查**：未掷骰不选步、`RandomLegal` 在开局骰 2 下 128 次同时抽到横向与非横向合法步、`chooseRandomMove({})` 与 `distanceToGoal`。

---

### 2.6 终端交互与全流程集成测试：[tests/move_tests.cpp](../tests/move_tests.cpp)（CTest: `moves`）

| 测试函数 | 覆盖的场景与核心断言 |
| --- | --- |
| `testInput()` | `parseMove` 空白容忍与 1-based→0-based 转换、6 类非法坐标拒绝、`promptPieceNumber` 重试与 EOF 退出 |
| `testColorPrompt()` | `promptHumanColor` 非法输入报错重试、选红/蓝、`menu` 返回、`quit` 与 EOF 退出 |
| `testDifficultyPrompt()` | `promptDifficulty` 选 `1`/`2`/空行回车默认 `Normal`/`3`、非法输入重试、`menu`/`quit`/EOF |
| `testMenu()` | 无局时继续/保存报错、主菜单无效输入与 EOF、含两次 `menu` 暂停再继续、玩家走后触发电脑自动回应并核对 1-based 回显与吃子 |
| `testLayoutInput()` | `promptLayout` 拒绝 8 种非法排列输入并成功重试、`default`/`menu`/`quit`/EOF |
| `testLayoutFromMenu(false/true)` | 分别以手动和 `random` 布阵开局（红/蓝玩家各一盘），校验 AI 随机布阵回调、摘要中的双方阵营/`First move: Red (You/AI)`/`Difficulty` 顺序、蓝人时红 AI 自动先落子 |
| `testCancelNewLayout()` | 暂停游戏（已选子 R2）后在新局的**选色**、**选难度**、**输入非法布阵**三个节点先后输入 `menu` 取消，验证原暂停局的棋盘、骰子、难度和已选子均完好无损并可继续走子 |
| `testPausedSelection()` | 选子前与选子后输入 `save` 原子存盘，重启会话从磁盘读档恢复后直接输入坐标完成走子且不重掷已有骰子（`rolls` 计数准确） |
| `testFinalTurnFromSave()` | 红方玩家与红方 AI 分别从“一步吃子到达 `[4,4]`”的存档恢复，验证不重掷已有骰子、按顺序打印吃子/终局棋盘/`Red wins!`/返回主菜单 |
| `testComputerCandidatesBeforeCapture()` | 校验电脑在缺号（骰 4 候选 `{3,6}`）吃掉自己另一候选 R6 后，界面仍准确打印吃子前的原始候选 `Available: 3 6` |
| `testQuitDuringTurn()` | 覆盖选子前后及有/无 EOF 情况下输 `quit` 立即退出且不提交走法 |
| `testValidation()` | 对红蓝双方的 `{3,6}` 缺号局面遍历 25 格验证移动方向（右/下/右下 vs 左/上/左上）、越界与非候选子拒绝 |
| `testCapturesAndWins()` | 6 组规则矩阵：进入敌方非角点起始格不获胜、吃己方、吃敌方、吃最后敌子胜、红到 `(4,4)` 胜、蓝到 `(0,0)` 胜，且终局后再调 `applyMove` 报错 |
| `testHumanTurn()` | `submitHumanMove` 无局/未掷骰/非法走法/越权代 AI 走棋拒绝，合法走法提交与换方 |
| `testSaveMenuAlias()` | 主菜单输入别名 `"save"` 映射至 `MenuAction::SaveGame` |

---

### 2.7 Botzone 协议与样例测试：[tests/botzone_tests.cpp](../tests/botzone_tests.cpp)（CTest: `botzone`）

使用 [tests/fixtures/](../tests/fixtures/) 下 5 份 JSON 请求样例（`botzone_layout.json`、`botzone_move_red_first.json`、`botzone_move_blue_split.json`、`botzone_move_win_in_one.json`、`botzone_move_blue_win_in_one.json`）运行以下 4 组测试：
1. **`testLayouts()`**：红/蓝双色合法 `layout` 返回 1～6 排列；拒绝字符串型 `"color": "0"` 与阵营/区域不匹配请求（确保 `stdout` 为空、诊断写 `stderr`）。
2. **`testMoves()`**：核对首步红 2 移动、蓝缺 4 仅移动 B3/B6、红/蓝一步直接进目标角获胜，以及右边界 `[2,4]` 棋子唯一向下走至 `[3,4]` 验证行列坐标编码。
3. **`testInvalidMoves()`**：覆盖半截畸形 JSON、缺失 `board`、`dice=0` 与同色重复编号棋子，确保非零退出且 `stdout` 完全纯净。
4. **`testWrappedBotzoneProtocol()`**：校验 Botzone 包装格式 `{"requests":[...],"responses":[...]}` 的布局、首步走子、字符串化内层请求均返回单行 `{"response": ...}`，并拒绝空 `requests`、非数组、畸形内层字符串与非对象条目。

---

### 2.8 课程裁判联调测试：[scripts/judger_match.py](../scripts/judger_match.py)（CTest: `botzone_judger`）

1. **`--check`（默认随 CTest 运行）**：
   - 验证 `judger` 同时下发双方布阵请求；
   - 验证 `{"code": 0}` / `{"code": 719}` 与 `{"layout": [1..6]}` / `{"layout": [6..1]}` 生成完全一致的棋盘；
   - 验证单方重复/越界布局判负、`双方均非法` 判 `display.winner == 2`；
   - 验证红方首步骰 2 与构造的蓝方缺 4（仅剩 `B1, B3, B6`）走子均通过 `judger`；
   - 注入非 JSON 串、越界走法与后退走法，确认 `judger` 准确返回 `INVALID_INPUT` / `INVALIDMOVE`。
2. **`--games N`（批量自博弈压测）**：
   - 对每步常规回合强制 `1.0s` 进程超时（首回合自动 `2.0s`）、步数严格 `< 80`，统计双色胜率及 `p95_ms`/`p99_ms`/`max_ms`，并将每盘完整日志写入 `build/bot/matches/` 供 `judger` 重放验证。

---

### 2.9 离线模拟与配对统计测试：[tests/simulation_tests.cpp](../tests/simulation_tests.cpp)（CTest: `simulation`）

仅在开启 `-DEINSTEIN_BUILD_TRAINING=ON -DBUILD_TESTING=ON` 时注册运行，覆盖以下验证：
1. **`testSelfPlayAndLimits()`**：
   - 验证 `runPairedMatches` 拒绝 `gameCount = 0`、奇数 `3` 以及超过场景数上限的 `6`；
   - 同配置 `RandomLegal` 自我配对赛（`2` 盘与 `4` 盘）验证红蓝互换后同场景两盘胜者镜像对称、`score == 0.5`、`winRate == 0.5`，且 `1` 对场景时 `standardError`/`ciLow`/`ciHigh` 均为 `std::nullopt`，`2` 对场景时 `standardError == 0.0`；
   - 将场景 2 的首步骰子改坏为 `7`，验证 `runPairedMatches` 立即报错中止并返回包含角色（`candidate as Red`）、场景 ID 与坏骰值的上下文。
2. **`testRoleStatistics()`**：
   - 构造 `Hard`（`maxNodes = 1, timeLimit = 0ms`）对阵 `RandomLegal` 的 24 场景 48 盘配对赛；
   - 手工逐盘逐手统计红/蓝胜率、场景均分标准误 $\text{SE}$ 与 `winRate ± 1.96 * SE` 95% 置信区间、`meanPlies`、双侧 `elapsedMs` 均值与 `P50/P95/P99/Max` 分位数，并与 `MatchReport` 逐一精密比对；
   - 验证 `Hard` 的 `hardDecisions`、`totalNodes`、`exhaustedCount`、`minDepth` 与 `meanDepth` 归因准确，同时 `RandomLegal` 对手的 `Hard` 统计字段全部保持为 0/空。

3. **`testScenarioFiles()` 与 `testScenarioParser()`** 加载三套正式文件并检查规模与场景 ID 交集。临时夹具覆盖空行、注释、行序、数值边界、缺列、多列、非法种子、重复 ID 和错误行号。
4. **`testScenarioStreams()`** 分别改变布局、骰子、策略种子，检查其余输入保持一致。`testRoleStatistics()` 同时检查实际对局在 69 步内结束。合法棋局无法耗尽 100 步骰列，步数上界见训练规划第 2.5 节。

---

## 三、后续待补充测试范围

随着训练模块阶段 2 推进（[training_plan.md](training_plan.md)）与平台上线迭代，还需补充以下测试：
1. **自动调参测试**：阶段 2 接入多候选搜索时，覆盖粗筛、细化与选型，并验证选型过程只使用训练集和验证集；
2. **线上复盘回归**：从 Botzone 正式对局抽取典型错步/关键中残局构造新夹具，补充至 `tests/ai_tests.cpp`。
