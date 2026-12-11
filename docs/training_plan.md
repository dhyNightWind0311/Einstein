# 爱因斯坦棋 AI 算法原理与参数训练执行指南

本文基于现有代码（[types.h](../include/einstein/types.h)、[evaluation.h](../include/einstein/evaluation.h)、[evaluation.cpp](../src/ai/evaluation.cpp)、[ai.h](../include/einstein/ai.h)、[ai.cpp](../src/ai/ai.cpp)）及整体规划（[outline.md](../outline.md)），先彻底讲清**四种已实现 AI 算法的运行流程与估价/搜索数学原理**，再给出**可直接落地执行**的参数训练、人机 55 开校准与 Botzone 竞赛调优完整流程。

---

## 一、现状与双轨训练目标

当前四项核心决策算法已全部就绪并有单元测试覆盖：
- **4 项特征 + 非线性缩放**：`expectedProgress`（默认 `0.45`）、`threat`（默认 `0.25`）、`winInOne`（默认 `0.30`）、`material`（默认 `0.00`）、`scale`（默认 `1.60`）；
- **4 种策略**：`RandomLegal`、`Greedy`（`Easy`）、2-ply `Expectiminimax`（`Normal`，支持 `noise` 扰动与必败步保护）、`IterativeExpectiminimax`（`Hard` 与 Botzone 共用，支持节点/时间预算与严格完整层回退）。

算法流程与原理见[第二节](#二四种算法流程与核心原理详解)；后续离线训练采用**双轨分离策略**（第[三](#三阶段-0搭建最小离线训练底座)～[八](#八阶段-5常量固化与实验报告收尾)节）：
1. **Normal 轻量校准轨道**：低成本微调 2-ply 权重，并通过人机试玩将本地默认难度校准到**与普通玩家 45%～55% 胜率（约 55 开）**。
2. **Hard（Botzone）精益求精轨道**：重点投入在搜索吞吐优化（NPS 与完成深度）、深层搜索独立调参、优势开局布阵筛选及裁判回归上，最大化 Botzone 竞赛表现。

---

## 二、四种算法流程与核心原理详解

### 2.1 状态估价是如何给出的？（终局 `±1` 与非终局估价）

在爱因斯坦棋中，只有一方进入对方角格（红进 `[4,4]`、蓝进 `[0,0]`）或吃光对方全部棋子才算终局，因此必须明确区分“**已经分出胜负的终局**”和“**还在对弈中的非终局局面**”。核心实现位于 [evaluation.cpp](../src/ai/evaluation.cpp)。

#### 1. 终局优先截断（硬胜负）
[evaluate](../src/ai/evaluation.cpp#L124-L135) 的第一件事就是检查 `game.winner`：
- 若 `game.winner` 有值：
  - `*game.winner == perspective`（视角方获胜）：直接返回 **`+1.0`**；
  - 否则（视角方失败）：直接返回 **`-1.0`**。

只要能直接走到或逼入终局，就完全绕开启发式特征，拿到绝对极值 `±1.0`。

#### 2. 非终局核心前置量：每枚棋子的“有效选中概率 $p_i$”
普通棋类只需要数子力，而爱因斯坦棋**每次只能按骰子选 1 枚子走**，棋子缺号后相邻棋子会继承它的骰子点数（所以吃掉多余或落后棋子反而常常会让前锋走得更快）。因此 [measureSide](../src/ai/evaluation.cpp#L30-L93) 先在 $O(6)$ 时间内为己方/敌方每枚存活棋子精确算出下一回合**被骰子选中的概率 $p_i$**：
- 枚举骰面 `d = 1..6`：
  1. 若编号 `d` 的本方棋子存活：必须选它，故 $p_d \mathrel{+}= \frac{1}{6}$；
  2. 若编号 `d` 已阵亡：向小找最近存活编号 `lower`，向大找最近存活编号 `higher`：
     - 若两者都存在：平分选中机会，$p_{\text{lower}} \mathrel{+}= \frac{1}{12}$，$p_{\text{higher}} \mathrel{+}= \frac{1}{12}$；
     - 若仅存其一 `only`（边界缺号）：全部归它，$p_{\text{only}} \mathrel{+}= \frac{1}{6}$。

只要某方场上至少有 1 枚子，必然恒有 $\sum_{i=1}^6 p_i = 1$。

> [!TIP]
> **手算直观示例（为什么有时自吃落后子反而变强）**：
> 假设红方非终局，原本剩 `R2`（距终点 3 步，`prog = 0.25`）和 `R5`（距终点 2 步，`prog = 0.50`）两子：
> - 掷 `1` 或 `2` 必走 `R2`；掷 `5` 或 `6` 必走 `R5`；掷 `3` 或 `4` 在 `R2`/`R5` 间平分（各占 `2/12 = 1/6`）。因此 $p_2 = 0.50$、$p_5 = 0.50$，推进度期望 `us.expectedProgress` $= 0.50 \times 0.25 + 0.50 \times 0.50 = 0.375$。
> - 一旦通过走子消除落后子 `R2`，场上只剩 `R5`，则骰面 `1..6` 全部集中到 `R5` 上（$p_5 = 1.00$），推进度期望瞬间跃升到 `1.00 * 0.50 = 0.500`；若 `R5` 本身距终点仅 1 步，甚至会让下一回合“一骰直接赢”的骰面数从 `4/6` 跳升至 `6/6`（百分百下回合赢）。

#### 3. 4 项归一化特征（全部对称作差，严格落在 `[-1, 1]`）
定义棋子 `(x, y)` 到己方目标角的**切比雪夫距离** [distanceToGoal](../src/ai/evaluation.cpp#L13-L16)：
- $d_i = \max(|\text{goal} - x_i|, |\text{goal} - y_i|) \in \{1,2,3,4\}$（非终局时不可能为 `0`），其中红方 `goal = 4`，蓝方 `goal = 0`（注意爱因斯坦棋斜走 `(+1,+1)` 也只算 1 步，所以真正最少的剩余步数就是切比雪夫距离，而不是曼哈顿距离）；
- 单子进度 $\text{prog}_i = 1.0 - \frac{d_i}{4} \in [0, 1)$（越靠近终点越接近 `1`）。

[extractFeatures](../src/ai/evaluation.cpp#L98-L122) 分别对视角方 `us` 与对手 `them` 计算以下 4 项并取 **`us - them`**：

| 特征字段 | 本方单侧计算公式 (`measureSide`) | 直观物理含义 | 单侧值域 / 差值范围 |
| --- | --- | --- | --- |
| `expectedProgress` | $\sum_{i} p_i \cdot \text{prog}_i$ | 下回合按骰子概率平均能推进到多靠前的位置；自动奖励“把高概率集中到前锋”的队列形态 | `[0, 1]` / `[-1, 1]` |
| `threat` | $\max_{i}\big(\text{prog}_i^2 \cdot (0.5 + 0.5\,p_i)\big)$ | 单兵冲线最大威胁度；防止平均进度相近时漏掉“对手某枚棋子已逼近门前且权重较高”的杀机 | `[0, 1]` / `[-1, 1]` |
| `winInOne` | $\frac{\text{下回合有可选棋子可一步获胜的骰面数}}{6.0}$ | 一步即胜的“听牌率”（满足 $d_i=1$ 或敌方仅剩 1 子且一步可吃光），无需调用 `generateLegalMoves` 即可 $O(6)$ 算出 | `[0, 1]` / `[-1, 1]` |
| `material` | $\frac{\text{存活棋子数}}{6.0}$ | 棋子数量差（默认权重 `0.00`，调参允许为小正/小负值） | `[0, 1]` / `[-1, 1]` |

#### 4. 线性加权 + `tanh` 非线性压缩：为什么非终局永远不会撞上终局 `±1`？
得到差值特征 $\mathbf{f}$ 后：
$$\text{score} = \mathbf{w}\cdot \mathbf{f} = w_1 \text{expectedProgress} + w_2 \text{threat} + w_3 \text{winInOne} + w_4 \text{material}$$
$$\text{evaluate}(\text{game}, \text{perspective}, \mathbf{w}) = \tanh(\text{scale} \times \text{score})$$
代码中强制权重满足归一化约束 $\sum_{k=1}^4 |w_k| = 1$：
- 由于每个特征差 $f_k \in [-1, 1]$，线性分数严格满足 $|\text{score}| \le \sum |w_k| |f_k| \le 1$；
- 默认 `scale = 1.60` 时，任何非终局局面估价都严格落在 $(-\tanh(1.60),\; +\tanh(1.60)) \approx (-0.922,\; +0.922)$ 内（即使在 Stage 2 扫描 `scale = 2.20` 时也严格在 $(-0.976,\; +0.976)$ 内）；
- **终局胜负固定为精确 `+1.0` / `-1.0`**，因此搜索树中哪怕最惨的劣势非终局也远优于必败 `-1.0`，哪怕再优的非终局也绝不会压过一步直接赢的 `+1.0`。

---

### 2.2 随机掷骰子下搜索是怎么进行的？（Expectiminimax 与等价骰面合并）

普通象棋/围棋的极小极大（Minimax）树只有“己方走、对手走”两种节点；但爱因斯坦棋中**未来的骰子点数在当下是未知随机事件**，必须引入**机会节点（Chance Node）**构成 **Expectiminimax 博弈树**（[ai.cpp](../src/ai/ai.cpp#L65-L173)）。

#### 1. 根节点（已知骰子） vs 未来节点（未知骰子）
- **根节点（`Phase::NeedMove`）**：此时轮到我走，且**我方本次骰子已经掷出并确定**（例如 `game.dice = 4`），不存在随机性。搜索直接遍历当前骰面对应的每一条合法走法 `m`。
- **未来任意回合切换时（`Phase::NeedRoll`）**：走完一步且尚未终局时，`applyMove` 会把 `phase` 设为 `NeedRoll`、把 `turn` 切给下一位行动方、`dice` 清空。搜索进入**掷骰机会节点**：分别试探 1～6 六个等概率骰面各占 $1/6$ 的期望均值。

```text
Root (我方 NeedMove，骰子已固定)
 ├── 我方走法 m1 ──▶ [Chance 节点: 对手 NeedRoll]   (剩余可走步数不变)
 │                    ├── 对手骰 1 (概率 1/6) ──▶ [Min 节点: 对手选最令我方分低的走法]
 │                    ├── 对手骰 2 (概率 1/6) ──▶ [Min 节点: ...]
 │                    └── ...                        ...
 │                        (若继续加深，对手走完后又进入我方 NeedRoll Chance 节点
 │                         ──▶ 我方骰 1..6 ──▶ [Max 节点: 我方选最有利走法])
 └── 我方走法 m2 ──▶ ...
```
- **Max 节点（己方决策层，`game.turn == rootColor`）**：己方可以主动挑最好的合法走法，取子节点估值**最大值**；
- **Min 节点（对手决策层，`game.turn != rootColor`）**：假设对手与自己一样理性，在**他自己掷出给定点数的前提下**会挑对根节点 `rootColor` 最不利的走法，取子节点估值**最小值**；
- **Chance 节点（掷骰期望层，`game.phase == Phase::NeedRoll`）**：骰子不受任何一方控制，按 `6` 个等概率结果取**加权平均**。

#### 2. 无损提速核心：`groupEquivalentDice` 等价骰面合并
如果不做合并，每个机会节点都要展开 6 支子树，深度每多一回合搜索量就乘以 `6 × 平均分叉数`。但实际局面进入中残局后，场上少子，不同骰面往往选中**完全相同的候选棋子集合**。

[groupEquivalentDice](../src/ai/ai.cpp#L65-L80) 遍历 `face = 1..6` 调用 `getSelectablePieces(game.board, game.turn, face)`，把返回**完全相同的候选棋子列表**的骰面归为一组 `DiceGroup`，记录代表骰面 `representative` 和重数 `count`（恒满足 $\sum \text{count} = 6$）：

> **数值示例**：假设接下来轮到蓝方掷骰，蓝方场上只剩 `{1, 5}` 两枚棋子：
> - 掷 `1` → 可选 `[1]`（重数 `count = 1`）
> - 掷 `2, 3, 4` → 可选均是 `[1, 5]`（合并为代表面 `2`，重数 `count = 3`）
> - 掷 `5, 6` → 可选均是 `[5]`（合并为代表面 `5`，重数 `count = 2`）
>
> **结果**：原本要算 6 棵子树的机会节点只需搜 **3 个代表面**，最后返回 `(1 * v1 + 3 * v2 + 2 * v5) / 6.0`——**数学结果与展开 6 面 100% 严格等价**（无任何近似误差），在中残局往往直接带来 **2×～6×** 速度提升。

---

### 2.3 迭代加深时如何对双方走棋状态进行估值？

`Hard` 策略（[searchHardMove](../src/ai/ai.cpp#L214-L275) + [searchValue](../src/ai/ai.cpp#L136-L173)）常让人疑惑两点：**“深度加深后有时停在我方走完、有时停在对手走完，估值怎么统一？”** 以及 **“预算时间一到停在半路怎么办？”** 实现上用了两项核心约定彻底解决：

#### 1. 两大核心约定：固定根节点视角 + 按真实走子步数（ply）扣减深度
1. **整棵树永远固定以根节点行动方 `rootColor` 为视角**（[ai.cpp#L143](../src/ai/ai.cpp#L143)）：
   - 无论当前停在己方走完还是对手走完，叶节点都调用 `evaluate(game, rootColor, weights)`，**分数高永远代表对根 AI 有利，分数低代表对根 AI 不利**（不像 Negamax 那样来回取负号）。
   - 对抗性通过 `searchValue`（[ai.cpp#L159-L171](../src/ai/ai.cpp#L159-L171)）自然完成：轮到 `rootColor` 时取 `max`，轮到对手时取 `min`。
2. **深度 `remainingMoves` 只统计“双方实际落子的步数（ply）”，掷骰机会节点不扣深度**：
   - 在 `NeedRoll` 机会节点递归时传相同的 `remainingMoves`（[ai.cpp#L151](../src/ai/ai.cpp#L151)）；
   - 只有执行了一步 `applyMove` 之后才传 `remainingMoves - 1`（[ai.cpp#L167](../src/ai/ai.cpp#L167)）。
   - 根候选 `candidate.child` 是根 AI 已经走完第 1 步（ply 1）后的状态，所以 `depth = d` 时传入 `remainingMoves = depth - 1`。

#### 2. 逐层展开对照表（`depth = 1, 2, 3, 4`）

| 迭代深度 `depth` | `searchValue` 的 `remainingMoves` | 搜索覆盖的真实过程 | 绝大多数非终局叶节点停在何时 | 估值方法与公平性 |
| --- | --- | --- | --- | --- |
| **`depth = 1`** | `0` | 根 AI 走 1 步（与 `Greedy` 完全等价） | 己方刚走完、即将轮到对手掷骰（`NeedRoll`, `turn=对手`） | `evaluate(leaf, rootColor)`；注意 `expectedProgress`/`threat`/`winInOne` 同时衡量了“我方新局势”和“对手下步所有 6 个骰面的威慑”，所有候选都在同一层位、完全可比 |
| **`depth = 2`** | `1` | 根 AI 走 1 步 → 对手掷骰期望 → 对手选最劣应手（与 `Normal` 完全等价） | 对手刚走完应手、即将轮到我方掷骰（`NeedRoll`, `turn=我方`） | 先由对手 `min` 选出对我方最伤的应对、再对对手骰面求均值，最终所有叶节点都在“对手回应后”按 `rootColor` 估值 |
| **`depth = 3`** | `2` | 根 AI → 对手骰望/应 → 我方下轮骰望 → 我方再选最好第 2 步 `max` | 我方走完第 2 步后 | 能看到“对手应手后我方大概率能反制吃子或冲线”，所有未提前终局的叶节点停在同深度 |
| **`depth = d`** | `d - 1` | 双方严格交替 `d` 步棋与中间 `d-1` 次掷骰机会层 | 奇数深度停在己方走完，偶数深度停在对手走完 | 只要 `d` 相同，全部候选的叶节点均从统一 `rootColor` 视角打分（遇到提前终局直接按 `±1.0` 返回，不受叶层数奇偶干扰） |

#### 3. 预算监控与“严格完整层提交”机制
在有时间限制（本地 `Hard` 限 `300 ms`，Botzone 限 `600 ms`）时，**绝对不能把搜了一半候选的深度和完整深度混在一起挑最大值**。`searchHardMove` 的流程严格保证安全退路：
1. **初始兜底与瞬时短路**：先置 `answer.move = legal.front()`；若仅有 1 步合法走法直接返回；若根候选里有直接赢（`child.winner == rootColor`）立即返回该步；
2. **逐节点检查预算（[enterNode](../src/ai/ai.cpp#L126-L134)）**：每次进入 `searchValue` 前同时检查 `steady_clock::now() >= deadline` 和 `nodes >= maxNodes`，一旦超限立刻置 `ctx.exhausted = true` 并逐层返回 `std::nullopt`；
3. **整层丢弃、不覆盖旧结果（[ai.cpp#L246-L270](../src/ai/ai.cpp#L246-L270)）**：
   - 在某一深度 `depth` 内，只要任一候选返回 `std::nullopt`（或该层循环后 `budgetExhausted(ctx)` 为真），直接 `break` 跳出整个迭代加深循环，**彻底抛弃当前残缺的 `depth` 层临时分数**；
   - 只有整个 `depth` 层所有候选全部无中断完成，才更新 `answer.move`（同样以 `1e-6` 容差随机打破平局）并递增 `answer.completedDepth = depth`；
   - 极端情况下连 `depth = 1` 都没搜完，`answer.move` 仍是最初保底的 `legal.front()`（保证合法）。

#### 4. 为什么从 `depth = 1` 每层重搜不慢？
很多同学担心“搜 `depth=4` 时已经重算了 `depth=1, 2, 3`，岂不是很浪费？”——在博弈树中完全相反：爱因斯坦棋每增加 1 个 ply 节点数大约膨胀 **12～20 倍**（约 $3\sim 5$ 个等价骰组 $\times$ $2\sim 4$ 步走法）。设分支增长因子 $b \approx 15$，第 $1\dots d-1$ 层的总节点数与第 $d$ 层之比约为：
$$\frac{b^{-1} + b^{-2} + \dots}{1} \approx \frac{1}{b - 1} \approx 6\%\sim 8\%$$
也就是说，重搜前序浅层只付出了不到 **8%** 的额外代价，就换来了极度简洁的无状态递归实现与“任意时刻被预算打断都能保留最优完整深度解”的安全保证。

---

### 2.4 四种算法的执行流程对照

四档策略在代码中有各自清晰的入口函数（统一由 [chooseMove](../src/ai/ai.cpp#L311-L323) 按 `AiStrategy` 分发）：

1. **`RandomLegal`（[chooseRandomLegalMove](../src/ai/ai.cpp#L20-L23)）**：
   - 输入：当前合法状态 `game` 与随机引擎 `engine`；
   - 流程：调用 `generateLegalMoves(game)` 生成全部合法走法，等概率随机挑 1 步返回；无策略参数偏好，主要用于训练阶梯赛最低基准线。
2. **`Easy` = `Greedy`（[chooseGreedyMove](../src/ai/ai.cpp#L25-L54)）**：
   - 输入：`game`、`EvaluationWeights`、`engine`；
   - 流程：枚举根部所有合法走法 → 对每步执行 `applyMove` 生成 1-ply 子状态 → 调用 `evaluate(child, game.turn, weights)` 打分（直接赢 `+1.0`）→ 在与最高分差小于 `tieTolerance = 1e-6` 的并列步中随机选 1 步输出。
3. **`Normal` = 2-ply `Expectiminimax`（[chooseNormalMove](../src/ai/ai.cpp#L178-L212)）**：
   - 输入：`game`、`AiConfig`（含 `weights` 与 `noise`）、`engine`；
   - 流程：枚举根部合法走法，若任一步直接获胜立即返回 → 否则调用 `scoreAfterRootMove` 固定展开第 2 层（对对手下轮 6 个骰面用 `groupEquivalentDice` 合并分组，每组内取对手所有合法应手的最低分，按组重数求 `/ 6.0` 期望）→ 若开启校准扰动 `noise > 0.0` 且该步不是必败步（`score > -0.99`），施加 `[-noise, +noise]` 均匀扰动并截断到 `[-0.985, 0.985]` → 以 `1e-6` 容差破除平局返回最优步。
4. **`Hard` / Botzone = `IterativeExpectiminimax`（[searchHardMove](../src/ai/ai.cpp#L214-L275)）**：
   - 输入：`game`、`AiConfig`（含 `weights` 与 `SearchBudget`）、`engine`；
   - 流程：设置截止时间 `deadline` 并置 `legal.front()` 为兜底走法 → 检查唯一走法与 1 步直胜短路 → `depth = 1 .. budget.maxDepth` 迭代加深调用 `searchValue(child, depth - 1, rootColor, weights, ctx)` → 仅当整层未触发超时/超节点时提交 `answer.move` 与 `completedDepth` → 返回 `HardSearchResult{move, completedDepth, nodes, budgetExhausted}`。

**默认内置配置与职责对照**（[makeAiConfig](../src/ai/ai.cpp#L277-L291)、[makeBotzoneAiConfig](../src/ai/ai.cpp#L293-L301)、[chooseAiLayout](../src/ai/ai.cpp#L303-L309)）：

| 预设入口 | `strategy` | 默认权重 `{prog, threat, winInOne, mat, scale}` | `noise` | 搜索深度与预算 | 初始布阵行为 (`chooseAiLayout`) |
| --- | --- | --- | --- | --- | --- |
| `makeAiConfig(Easy)` | `Greedy` | `{0.45, 0.25, 0.30, 0.00, 1.60}` | `0.00` | 固定 1-ply | `sampleLayout(engine)` 随机布阵 |
| `makeAiConfig(Normal)` | `Expectiminimax` | `{0.45, 0.25, 0.30, 0.00, 1.60}` | `0.00`（阶段 3 按体感调） | 固定 2-ply（我走→对手骰望/应） | `sampleLayout(engine)` 随机布阵 |
| `makeAiConfig(Hard)` | `IterativeExpectiminimax` | `{0.45, 0.25, 0.30, 0.00, 1.60}` | `0.00` | `maxDepth=8, maxNodes=0, timeLimit=300ms` | 当前占位 `{1,2,3,4,5,6}`，待阶段 4.3 筛选 Top 池 |
| `makeBotzoneAiConfig()` | `IterativeExpectiminimax` | `{0.45, 0.25, 0.30, 0.00, 1.60}` | `0.00` | `maxDepth=10, maxNodes=0, timeLimit=600ms` | 复用 `Hard` 布阵逻辑 |

---

### 2.5 其他常见疑惑集中澄清

1. **为什么固定深度搜索下的非终局特征不包含“当前轮到谁行动（`turn` / 先手优势）”？**
   - 在同一深度 `depth` 下，所有未提前终局的叶节点停在**完全相同的行动阶段**（要么全部是“我刚走完、对手即将掷骰”，要么全部是“对手刚走完、我即将掷骰”），整层横向对比时 `turn` 是个常数，加入 `us - them` 对称特征会引入毫无意义的全局平移。只有在做变长静止搜索（Quiescence）或拟合绝对胜率网络时才需要传入行动方标记。
2. **为什么子力差 `material` 默认权重是 `0.00`，调参还允许取负值（如 `-0.10`）？**
   - 与国际象棋“多一个兵总比少一个兵好”不同，爱因斯坦棋往往**越精简越好走**。保留过多的后排小棋子会分走骰子概率；而且 `expectedProgress` 和 `winInOne` 已经通过 $p_i$ 隐含了少子的利弊。若额外重奖“多子”，AI 可能不敢自吃清障；给极小或微负 `material`（或交由阶段 2 自动调参判断）往往反而能学会果断弃冗冲线。
3. **为什么给 `Normal` 加 `noise` 做 55 开校准，不会让 AI 走出白白送死的昏招？**
   - [chooseNormalMove](../src/ai/ai.cpp#L190-L197) 设了三层护栏：① 一旦根走法存在“一步直胜”，**在加噪声前直接短路返回**，绝不错过赢棋；② 只有当非直胜步的 2-ply 估值 `score > -0.99` 时才叠加噪声（`-1.0` 代表对方某种骰下几乎必输，强制不加噪）；③ 加完噪声后**强制 `std::clamp(..., -0.985, 0.985)`**，确保加噪后的普通步也绝不会把原本安全步压到比“必败步（`-1.0`）”更低。因此 `noise` 只会让 AI 在若干胜率差距不大或略有讲究的普通步里偶尔次优一步，制造“有来有回”的对弈感。
4. **为什么不能直接把常规棋类的 Alpha-Beta 剪枝直接套进 `Hard` 里？**
   - 普通 Alpha-Beta 剪枝成立的前提是**所有层都是严格 Max / Min 极值节点**；而 `searchValue` 的 `NeedRoll` 层是求**加权期望值（平均数）**，一个极小/极大子节点并不能单独剪掉其余骰面兄弟节点（除非使用利用全局上下界 `[-1, +1]` 的专用机会节点剪枝 **Star1 / Star2**）。盲目套普通 Alpha-Beta 会算错期望值导致实力倒退；若阶段 4.1 要加 Star1/Star2，必须用无剪枝 `searchValue` 做严格数值相等回归。
5. **为什么说一盘爱因斯坦棋总步数严格 `< 80` 步，预生成 100 步骰列就 100% 够用？**
   - 红方 6 枚棋子出发坐标和 $\sum_{i=1}^6 (x_i + y_i) = 0 + 1 + 2 + 1 + 2 + 2 = 8$；只要还未进终局格 `[4,4]`（该格是唯一满足 `x+y = 8` 的格子），所有非终局格均满足 `x+y <= 7`。由于红方每步必使该子 `x+y` 至少 `+1`（斜走 `+2`），且被吃子不能继续移动，红方所有非终局移动总数最多为 $\sum_{i=1}^6 \big(7 - (x_i^{(0)} + y_i^{(0)})\big) = 42 - 8 = 34$ 步，外加至多 `1` 步踏入 `[4,4]` 终局，故红方最多走 **35 步**。对称地，蓝方出发坐标和为 `40`，非终局 `x+y >= 1`，每步至少 `-1`，蓝方最多也只走 **35 步**。双方交替且终局那一步只有胜方会走，因此整盘总步数严格 $\le 35 + 34 = 69 < 80$。即使全部 6 子都走最慢斜折线，`100` 个预生成骰子也绝无耗尽可能。
6. **离线“训练”到底在训什么，和深度学习一样吗？**
   - 我们训练轨道**优化的不是神经网络**，而是轻量高速、零外部依赖的决策参数：
     - `Normal` 轨道优化 `{expectedProgress, threat, winInOne, material, scale}` 与人机试玩 `noise`；
     - `Hard` 轨道优化搜索热路径实现（提升每 300ms/600ms 内完成的 `depth`）、适合深层搜索的独立 `weights`/`scale`，以及开局初始布阵优势池 `chooseAiLayout(Difficulty::Hard)`。
     - 因为没有大参数表，训练出的常数直接写回 C++ 源码常量，既能瞬间在终端毫秒启动，也能直接打包成单个提交文件跑进 Botzone 256MB 内存约束。

---

## 三、阶段 0：搭建最小离线训练底座

阶段 0 已完成。配置读写、固定场景生成、红蓝互换配对、统计与 CSV 导出、训练集和验证集基线评估均已接通。阶段 1 使用验证集进行基准阶梯赛，阶段 2 在 `einstein_tune` 中加入多候选搜索。

### 3.1 对齐配置格式与实现 `loadAiConfig` / `saveAiConfig`（✅ 已完成）

[configs/ai_default.txt](../configs/ai_default.txt) 已更新为与当前 [EvaluationWeights](../include/einstein/evaluation.h#L16-L22) 和 [AiConfig](../include/einstein/ai.h#L30-L35) 一致的 12 键格式：

```ini
rule_version=course_v1
feature_version=2
strategy=Expectiminimax
expected_progress=0.45
threat=0.25
win_in_one=0.30
material=0.00
scale=1.60
noise=0.00
max_depth=8
max_nodes=0
time_limit_ms=300
```

[ai.h](../include/einstein/ai.h#L40-L44) / [ai.cpp](../src/ai/ai.cpp#L342-L530) 已实现配置读写与权重归一化，并有 [ai_tests.cpp](../tests/ai_tests.cpp#L21-L180) 覆盖：
- `loadAiConfig(path)`：忽略空行与 `#` 注释、裁剪首尾空白，严格核验 12 个必需键全部存在且不重复、无未知键、`rule_version == "course_v1"`、`feature_version == 2`、已知 `strategy` 枚举值，并用 `std::locale::classic()` 与 `std::from_chars` 检验数值有限性、`scale > 0.0`、`noise >= 0.0` 与非负整数预算；异常时返回带行号的可读错误；
- `saveAiConfig(path, config)`：写文件前完成同等级参数校验（不合法绝不覆盖原文件），按 `max_digits10` 无损写回 12 键配置；
- `normalizeWeights(EvaluationWeights&)`：按 $\sum |w_k| = 1$ 原地归一化（保留各自正负号与 `scale`），确保不同候选在统一 `scale` 下公平对比且 `scale * sum` 不饱和；若出现 `NaN`/`Inf` 或四项全零则拒绝并保持入参不变。

### 3.2 实现无界面配对模拟器（`simulation.h` / `simulation.cpp`，✅ 已完成）

对应实现：[simulation.h](../include/einstein/simulation.h)、[simulation.cpp](../src/training/simulation.cpp)、[simulation_tests.cpp](../tests/simulation_tests.cpp)：
1. **数学步数上界与固定骰序列**：
   - 如第 [2.5 节](#25-其他常见疑惑集中澄清)所证，任意一盘总步数严格 $\le 69 < 80$；
   - `makeScenario` 生成 `Scenario`（含唯一 `id`、`Layout redLayout`、`Layout blueLayout`、`std::array<int, 100> diceRolls` 与 `std::uint32_t strategySeed`）；预生成 **100 步**骰列保证绝对走完，若 `playGame` 耗尽 100 步仍未终局或遇到非法走法/越界骰点，直接报错中止，不视为和棋。
2. **三流隔离**：
   - 场景生成使用 `std::mt19937(layoutSeed)` 与 `std::mt19937(diceSeed)`；对局内 AI 决策使用 `std::mt19937(scenario.strategySeed)`；
   - 预生成骰序列仅由 `playGame` 按着数 `ply` 逐个填入 `game.dice`，严禁提前泄露给决策函数。
3. **配对评估 `runPairedMatches` 与统计指标**：
   - 每个场景固定跑两盘（第 1 盘 Candidate 执红 vs Opponent 执蓝；第 2 盘 Opponent 执红 vs Candidate 执蓝），使用同一初始布局和按行动步索引的同一骰子序列；
   - 场景配对得分 $s_i \in \{0.0, 0.5, 1.0\}$（两盘全胜记 `1.0`、各胜一盘记 `0.5`、全负记 `0.0`）；
   - 以“场景”为独立单元计算平均胜率 $\bar{s}$、先/后手胜率、`meanPlies`，当配对数 $N > 1$ 时计算样本标准误 $\text{SE} = \sqrt{\frac{1}{N(N-1)}\sum (s_i - \bar{s})^2}$ 及 95% 置信区间 $\bar{s} \pm 1.96 \cdot \text{SE}$；
   - 内部 `summarizeSide` 统计双侧每步毫秒耗时分布（平均、`P50`、`P95`、`P99`、`Max`）以及 `Hard` 模式下的 `hardDecisions`、`totalNodes`、`exhaustedCount`、`meanDepth` 与 `minDepth`。

### 3.3 划分互不重叠的三套场景文件（✅ 已完成）

每行按 `layout_seed dice_seed strategy_seed` 排列。每套的布局种子升序排列，骰子种子与策略种子分别使用该区间的固定乱序排列，每行三个种子互异。三套使用独立区间，配对赛按文件行序取场景。

| 场景文件 | 用途 | 配对数 | 总盘数 | 种子区间 |
| --- | --- | ---: | ---: | --- |
| [train.txt](../configs/experiments/train.txt) | 候选粗筛 | 300 | 600 | `1000..1299` |
| [validation.txt](../configs/experiments/validation.txt) | 基准阶梯赛与选优 | 500 | 1,000 | `2000..2499` |
| [test.txt](../configs/experiments/test.txt) | 冻结后的独立评估 | 1,000 | 2,000 | `3000..3999` |

> [!IMPORTANT]
> 严禁在调参选型过程中读取或提前偷看 `test.txt` 成绩；只有在 `train.txt` 和 `validation.txt` 上锁定唯一候选参数后，才允许运行一次 `test.txt` 做终测验收。

### 3.4 准备基准配置文件与命令行入口（✅ 阶段 0 已完成）

1. **五份基准配置文件（`configs/`，✅ 已就绪）**：
   - [ai_default.txt](../configs/ai_default.txt)：默认 12 键配置，使用 Normal 手工基线。
   - [ai_random.txt](../configs/ai_random.txt)：`strategy=RandomLegal`
   - [ai_easy.txt](../configs/ai_easy.txt)：`strategy=Greedy` + 手工基线 `{0.45, 0.25, 0.30, 0.00, scale=1.60}`
   - [ai_normal_baseline.txt](../configs/ai_normal_baseline.txt)：`strategy=Expectiminimax` + 手工基线 `{0.45, 0.25, 0.30, 0.00, scale=1.60}`
   - [ai_hard_baseline.txt](../configs/ai_hard_baseline.txt)：`strategy=IterativeExpectiminimax` + 手工基线 + `max_depth=8, time_limit_ms=300`
2. **命令行工具与公共解析库（[training_cli.h](../apps/training_cli.h)、[arena_main.cpp](../apps/arena_main.cpp)、[tune_main.cpp](../apps/tune_main.cpp)）**：
   - `einstein_arena`（✅ 已完整实现）：支持 `--candidate`、`--opponent`、`--suite`、`--games`、`--output`，运行配对赛、导出明细 CSV 并打印双方耗时与 `Hard` 搜索统计；
   - `einstein_tune`（⚠️ 底座就绪，待阶段 2 接入搜索循环）：已接通参数解析、配置/场景加载、`train`/`validation` 场景零交集校验、双套评估打印与 `--output` 配置保存（当前评估 `--initial` 后直接写回，阶段 2 再植入候选生成、Top 3 粗筛与局部细化循环）；
   - `CMakeLists.txt` 已在 `EINSTEIN_BUILD_TRAINING=ON` 且 `BUILD_TESTING=ON` 下注册 [simulation_tests.cpp](../tests/simulation_tests.cpp)（CTest 名称 `simulation`）。统一构建与测试命令：

```bash
cmake -S . -B build/train -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DEINSTEIN_BUILD_TRAINING=ON -DBUILD_TESTING=ON
cmake --build build/train --parallel 2
ctest --test-dir build/train --output-on-failure --no-tests=error
```

### 3.5 训练底座核心算法与工作流详解

为方便在阶段 1～4 直接排查实验数据与调参逻辑，下述为训练底座已实现的核心算法细节：

1. **确定性场景加载与去重工作流（[loadScenarioFile](../src/training/simulation.cpp#L104-L160)）**
   - 逐行读取并跳过空白/注释行后，用 `std::from_chars` 严格解析 3 个无符号 32 位十进制整数 `(layoutSeed, diceSeed, strategySeed)`（不允许第 4 列或负数）；
   - 自动构造唯一标识 `id = "<layoutSeed>-<diceSeed>-<strategySeed>"` 并用 `seenIds` 集合拦截同一文件内重复行；
   - 对每行调用 `makeScenario` 生成固定红/蓝开局排列与 100 步骰序列——同一工具链下，种子行相同即可重放相同的开局与骰列。跨 C++ 标准库复现实验时需核对生成结果，因为洗牌与均匀整数分布的实现可以不同。
2. **无界面单局执行与耗时采样（[playGame](../src/training/simulation.cpp#L162-L208)）**
   - 由 `initializeBoard(redLayout, blueLayout)` 建初始红方先手棋盘（`turn = Red`, `phase = NeedRoll`），并独立实例化 `std::mt19937 strategyEngine(scenario.strategySeed)`；
   - 循环推进 `ply = 0..99`：取出 `scenario.diceRolls[ply]` 填入 `game.dice` 并设为 `NeedMove`；
   - 根据行动方 `mover` 选择 `redConfig`/`blueConfig`：当策略为 `IterativeExpectiminimax` 时直接调用 `searchHardMove` 记录 `completedDepth`、`nodes`、`budgetExhausted`，否则通过 `chooseMove` 决策；同时用 `std::chrono::steady_clock` 仅包裹单步搜索计时，排除棋盘更新开销；
   - 调 `applyMove` 提交落子（一旦返回错误文本说明引擎输出非法步，立即附带 `scenario.id`/`ply`/`mover`/`dice` 中止批次），分出胜负立刻返回 `GameReport`。
3. **配对互换方差缩减与分位数统计（[runPairedMatches](../src/training/simulation.cpp#L210-L272) & [summarizeSide](../src/training/simulation.cpp#L34-L79)）**
   - 每个场景跑第 1 盘（Candidate 执红）与第 2 盘（Candidate 执蓝），直接消除先手优势与个别运气骰列引起的系统偏差，配对得分只能取 `0.0 / 0.5 / 1.0`；
   - 当配对数 $N > 1$ 时以场景样本 $s_1 \dots s_N$ 计算无偏标准误 $\text{SE} = \sqrt{\frac{\sum (s_i - \bar{s})^2}{N(N-1)}}$ 与 95% 置信区间 $\bar{s} \pm 1.96\cdot \text{SE}$；
   - `summarizeSide` 先跨场景收集对应阵营每步耗时 `elapsedMs`，排序后对分位数 $p \in \{0.50, 0.95, 0.99\}$ 按位置 $\lceil p \cdot M \rceil - 1$ 取值，同时只对包含 `completedDepth` 的决策汇总 `Hard` 搜索统计，确保不同难度混战时统计归因互不串台。
4. **命令行执行流与防御护栏（[arena_main.cpp](../apps/arena_main.cpp) & [tune_main.cpp](../apps/tune_main.cpp)）**
   - **参数与数据流防呆**：`parseOptions` 要求所有必选 `--参数` 成对出现且拒绝缺失、重复、未知项和把 `--` 开关误作值；`parseGameCount` 要求 `--games` 必须为正偶数（与 `runPairedMatches` 配对数一致）；
   - **`einstein_arena` 明细输出**：每盘一行写出标准 6 列 CSV（表头 `scenario_id,candidate_color,winner,plies,candidate_win,pair_score`）到 `data/metrics/*.csv` 供阶段 1/2/4 复核与绘图，并在终端打印红/蓝分项胜率、SE、CI 与双侧耗时分位；
   - **`einstein_tune` 训练集/验证集隔离守卫**：启动评估前即比对 `train` 与 `validation` 的全部 `scenario.id`，只要发现任意重复 ID 立即抛错中止，从程序层杜绝数据集交叉污染。

---

## 四、阶段 1：基准阶梯赛与耗时摸底（不调参）

在 `validation.txt`（500 组配对 = 1,000 盘）上检验现有手工基线是否形成清晰强度梯度，并摸底 `Hard` 的实际搜索深度：

```bash
# 1. Easy (Greedy) vs RandomLegal
./build/train/einstein_arena \
  --candidate configs/ai_easy.txt \
  --opponent configs/ai_random.txt \
  --suite configs/experiments/validation.txt \
  --games 1000 \
  --output data/metrics/step1_easy_vs_random.csv

# 2. Normal (2-ply) vs Easy (Greedy)
./build/train/einstein_arena \
  --candidate configs/ai_normal_baseline.txt \
  --opponent configs/ai_easy.txt \
  --suite configs/experiments/validation.txt \
  --games 1000 \
  --output data/metrics/step1_normal_vs_easy.csv

# 3. Hard (Iterative, 300ms) vs Normal (2-ply)
./build/train/einstein_arena \
  --candidate configs/ai_hard_baseline.txt \
  --opponent configs/ai_normal_baseline.txt \
  --suite configs/experiments/validation.txt \
  --games 1000 \
  --output data/metrics/step1_hard_vs_normal.csv
```

**验收标准与记录表**：
- 三组对局的**非法行动数与 100 步异常次数必须全为 0**；
- 胜率呈现单调阶梯：`Easy >> RandomLegal`、`Normal > Easy`、`Hard > Normal`（95% 置信区间下界显著高于 `0.50`）；
- 记录 `Normal` 单步耗时（预期 `< 1 ms`）与 `Hard` 在 300ms 时限下的平均/最低 `completedDepth`、`P95`/`P99` 耗时，作为阶段 4 优化的对比基线：

| 对阵组合 | 盘数 | 候选胜率 ± 95% CI | 先手红胜率 / 后手蓝胜率 | 平均步数 | 候选 P95 耗时 (ms) | 非法步 |
| --- | --- | --- | --- | --- | --- | --- |
| `Easy` vs `RandomLegal` | 1000 | 待实测填入 | - | - | - | 0 |
| `Normal` vs `Easy` | 1000 | 待实测填入 | - | - | - | 0 |
| `Hard` vs `Normal` | 1000 | 待实测填入 | - | - | - | 0 |

---

## 五、阶段 2：`Normal` 权重轻量两段调参

200 盘对局的胜率标准误约 3%，微小扰动（`±0.05`）容易被骰子随机噪声淹没。固定 2-ply `Expectiminimax` 与 $\sum |w_k| = 1$，采用**“大跨度粗筛 → 局部细化 → 独立终测”**三步完成：

### 5.1 粗筛（`train.txt`，600 盘 / 候选）
`einstein_tune` 生成 18～24 组跨度较大的候选权重：
- `expected_progress` 取 `{0.30, 0.45, 0.60}`；
- `win_in_one` 取 `{0.20, 0.35}`；
- `material` 取 `{-0.10, 0.00, +0.10}`；
- 剩余预算 `1.0 - |expected_progress| - |win_in_one| - |material|` 分给 `threat`（过滤掉 `threat < 0.05` 的无效组合后归一化）。

每组候选在 `train.txt` 对抗混合对手池（例如 **300 盘 `ai_easy.txt` + 300 盘 `ai_normal_baseline.txt`**），选出综合得分最高的 **Top 3** 组合。

### 5.2 局部细化与验证（`validation.txt`，1,000 盘 / 候选）
对粗筛 Top 3 分别做以下微调（共约 10～12 组入围候选）：
- 对单维权重施加 `±0.10` 扰动并重新归一化（保持 `material` 允许为负或 0）；
- 对目前最优权重额外扫描 `scale ∈ {1.20, 1.60, 2.20}`。

执行命令在 `validation.txt`（1,000 盘）上直接与 `ai_normal_baseline.txt` 配对决选出胜率最高的候选输出到 `configs/ai_normal_candidate.txt`：

```bash
./build/train/einstein_tune \
  --initial configs/ai_normal_baseline.txt \
  --opponent configs/ai_normal_baseline.txt \
  --train-suite configs/experiments/train.txt \
  --validation-suite configs/experiments/validation.txt \
  --train-games 600 \
  --val-games 1000 \
  --output configs/ai_normal_candidate.txt
```

### 5.3 独立终测（`test.txt`，2,000 盘）

版本冻结后，在从未参与调参的 `test.txt` 上跑唯一一次独立终测：

```bash
./build/train/einstein_arena \
  --candidate configs/ai_normal_candidate.txt \
  --opponent configs/ai_normal_baseline.txt \
  --suite configs/experiments/test.txt \
  --games 2000 \
  --output data/metrics/step2_normal_final_eval.csv
```

**晋级判据**：若候选在 `test.txt` 上的胜率高于 `0.50`（或统计显著不劣于手工基线且无明显退化），采用新权重作为 `Normal` 正式权重；否则保留手工基线 `{0.45, 0.25, 0.30, 0.00, scale=1.60}`。

---

## 六、阶段 3：`Normal` 人机 55 开体感校准

AI 互打只反映相对棋力，最终面向玩家的 `Normal` 需通过真机试玩校准到“有来有回、约 55 开”：

1. 编译运行本地终端：`./build/release/einstein_cli`；
2. 选用 `Normal` 难度，至少完整对弈 **10～20 盘**（**红方、蓝方各占一半**，覆盖手动/随机布阵），记录人类实际胜率：

| 人类实测胜率 | 判断 | 校准操作 |
| --- | --- | --- |
| **45% ～ 55%** | 达到 55 开目标 | 直接定版（保持 `noise = 0.00`） |
| **< 35%（AI 偏强）** | 2-ply 对普通玩家压迫感过强 | 保持 2-ply 搜索，**仅在 `makeAiConfig(Difficulty::Normal)` 上调 `noise`**，按 `0.03 → 0.05 → 0.08` 逐档试玩复测（有必败步保护，见 [2.5 节](#25-其他常见疑惑集中澄清)，不会引发离谱送子） |
| **> 65%（AI 偏弱）** | 2-ply 容易被人类看穿 | 将 `Normal` 的搜索策略微调至 `IterativeExpectiminimax`（如 `maxDepth = 3` 配小节点上限 `maxNodes = 250`）或复查权重是否过度保守 |

---

## 七、阶段 4：`Hard`（Botzone 竞赛级）精益求精专项流程

当前 [adapters/botzone/protocol.cpp](../adapters/botzone/protocol.cpp)、[judger.cpp](../judger.cpp)、本地整盘联调脚本（[judger_match.py](../scripts/judger_match.py)）以及单文件提交打包脚本（[bundle_botzone.py](../scripts/bundle_botzone.py)）均已打通并通过验收；当前 `makeBotzoneAiConfig()` 默认使用 `timeLimit = 600ms, maxDepth = 10`。在此基础上按收益从高到低依次打磨 `Hard` 引擎：

### 7.1 第一优先级：搜索热路径提速（先提高深度，再调参数）
1. 在 `searchHardMove` 内部采用**紧凑棋盘表示**（直接维护红蓝 1～6 号棋子坐标数组 `std::array<Position, 7>` 与存活掩码）和**栈上定长走法数组** `std::array<Move, 6>`，彻底消除递归树中反复拷贝 `Board` 和堆分配 `std::vector` 的开销；
2. 根部与内部走法排序（优先立即获胜、吃子、靠近目标角）；
3. 用阶段 1 的同一条 `einstein_arena` 命令复测（固定 `time_limit_ms=300`）：
   - 对比优化前后的每秒搜索节点数（NPS）与 `completedDepth` 分布（目标是开中局稳定完成 Depth 3～4，残局进入 Depth 5+ 甚至算穿终局）；
   - 验证优化后 `Hard` 对原版 `Hard`（同 300ms 时限）在 `validation.txt`（1,000 盘）上有显著胜率提升。
4. （可选进阶）若追求更高深度：加入紧凑置换表或 Star1/Star2 机会节点边界剪枝，**开启前必须在 `ai_tests.cpp` 中用无剪枝 `searchValue` 做数值完全一致性回归测试**。

### 7.2 第二优先级：`Hard` 深层权重独立调参
深层搜索（Depth 3～4+）能自己看清几步后的吃子与杀棋，往往比 2-ply 更依赖精确的推进度与子力机动性权衡：
1. 在真实 `Hard` 时限（或固定等价节点预算如 `max_nodes=8000` 以消除机器负载波动）下运行 `einstein_tune`：
   ```bash
   ./build/train/einstein_tune \
     --initial configs/ai_hard_baseline.txt \
     --opponent configs/ai_hard_baseline.txt \
     --train-suite configs/experiments/train.txt \
     --validation-suite configs/experiments/validation.txt \
     --train-games 600 \
     --val-games 1000 \
     --output configs/ai_hard_candidate.txt
   ```
2. 冻结后在 `test.txt`（2,000 盘）上与 `ai_hard_baseline.txt` 跑独立对比：
   ```bash
   ./build/train/einstein_arena \
     --candidate configs/ai_hard_candidate.txt \
     --opponent configs/ai_hard_baseline.txt \
     --suite configs/experiments/test.txt \
     --games 2000 \
     --output data/metrics/step4_hard_final_eval.csv
   ```

### 7.3 第三优先级：Botzone 优势布阵模板池筛选
利用出发区几何特性——例如红方内部 `[1,1]` 格（对应 Botzone 请求 `region` 索引 4）是唯一距离目标角 `[4,4]` 仅 3 步的格位，且角落 `[0,0]` 格（对应排列第 0 位）易被阻挡、边缘两翼易灵活推进/自吃：
1. 构造 15～25 个有代表性的布局模板（涵盖“中号如 `3/4` 占 `[1,1]` 突进”、“大号 `5/6` 置前压迫”、“大小号交错护航”等思路）；
2. 在固定 `Hard` 走子引擎下，让候选布局在 `validation.txt` 的预生成骰序列上与随机布局池对打配对赛（500～1,000 盘）；
3. 选出 `test.txt` 上稳居前列的 **Top 3～5 布局模板**写入 `chooseAiLayout(Difficulty::Hard, engine)`，实战时从池中等概率抽取，避免被同一对手针对性破解。

### 7.4 第四优先级：单文件联调、裁判回归与线上复盘
1. 每次修改 `Hard` 搜索引擎或参数后，重新运行 `python3 scripts/bundle_botzone.py` 生成最新单文件，并用 [judger_match.py](../scripts/judger_match.py) 针对 `einstein_botzone` 与打包产物各跑至少 50 盘整盘联调，确认 0 超时、0 格式错误、0 非法步；
2. 核查线上时间预算安全余量：Botzone 常规回合限时 `1s / 256MB`（仅首回合可放宽至 2s，而本队首回合处于瞬时完成的 `layout` 阶段），因此保持 `makeBotzoneAiConfig()` 的 `600 ms` 上限（或经线上 `P99` 压测后小幅微调），确保端到端加上进程冷启动、JSON 解析和网络抖动后仍远低于 `1s`；
3. 收集 Botzone 平台实战败局，提取关键局面的棋盘与骰子注入 [ai_tests.cpp](../tests/ai_tests.cpp) 作为长期回归用例。

---

## 八、阶段 5：常量固化与实验报告收尾

1. **零外部文件依赖固化**：将经 `test.txt` 终测确认的 `Easy`、`Normal`（含校准后的 `noise`）、`Hard`（含 Botzone 专用预算与 Top 布阵模板池）参数全部写入 C++ 常量（`makeAiConfig(Difficulty)`、`makeBotzoneAiConfig()`、`chooseAiLayout(Difficulty, engine)`），确保提交的 `einstein_cli`、`einstein_botzone` 与 `botzone_submit.cpp` 开箱即用；
2. **重新打包与全量回归**：执行单文件打包及 `ctest --output-on-failure`，确认本地 CLI 与 Botzone 单文件产物全部一致通过；
3. **报告填报（[docs/report.md](../docs/report.md)）**：将 `data/metrics/*.csv` 与线上对局中真实测得的胜率、95% 置信区间、NPS、耗时分布与人机 55 开试玩记录如实填入实验报告（未实测的数据绝不虚构）。
