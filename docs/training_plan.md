# 爱因斯坦棋 AI 参数训练与校准执行指南

本文基于现有代码（[types.h](../include/einstein/types.h)、[evaluation.h](../include/einstein/evaluation.h)、[ai.h](../include/einstein/ai.h)、[ai.cpp](../src/ai/ai.cpp)）及整体规划（[outline.md](../outline.md)），给出**可直接落地执行**的参数训练、人机 55 开校准与 Botzone 竞赛调优完整流程。

---

## 一、现状与双轨训练目标

当前四项核心决策算法已全部就绪并有单元测试覆盖：
- **4 项特征 + 缩放**：`expectedProgress`（默认 `0.45`）、`threat`（默认 `0.25`）、`winInOne`（默认 `0.30`）、`material`（默认 `0.00`）、`scale`（默认 `1.60`）；
- **4 种策略**：`RandomLegal`、`Greedy`（`Easy`）、2-ply `Expectiminimax`（`Normal`，支持 `noise` 扰动与必败步保护）、`IterativeExpectiminimax`（`Hard`，支持节点/时间预算与完整层回退）。

训练采用**双轨分离策略**：
1. **Normal 轻量校准轨道**：低成本微调 2-ply 权重，并通过人机试玩将本地默认难度校准到**与普通玩家 45%～55% 胜率（约 55 开）**。
2. **Hard（Botzone）精益求精轨道**：重点投入在搜索吞吐优化（NPS 与完成深度）、深层搜索独立调参、优势开局布阵筛选及裁判回归上，最大化 Botzone 竞赛表现。

---

## 二、阶段 0：搭建最小离线训练底座

目前 [simulation.h](../include/einstein/simulation.h)、[simulation.cpp](../src/training/simulation.cpp)、[arena_main.cpp](../apps/arena_main.cpp)、[tune_main.cpp](../apps/tune_main.cpp) 仍为占位，[configs/ai_default.txt](../configs/ai_default.txt) 仍为旧版 5 特征键名。开始跑实验前先依次补齐以下四块基础设施：

### 2.1 对齐配置格式与实现 `loadAiConfig` / `saveAiConfig`

更新 [configs/ai_default.txt](../configs/ai_default.txt) 为与当前 [EvaluationWeights](../include/einstein/evaluation.h#L16-L22) 和 [AiConfig](../include/einstein/ai.h#L30-L35) 一致的键值格式：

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

在 [ai.h](../include/einstein/ai.h) / [ai.cpp](../src/ai/ai.cpp) 实现配置读写与校验：
- `loadAiConfig(path)`：严格核验 `rule_version == "course_v1"`、`feature_version == 2`、`strategy` 枚举值、各数值有限性（`std::isfinite`）与非负预算；遇到缺失或非法键时返回可读错误并允许回退内置默认；
- `normalizeWeights(EvaluationWeights&)`：在调参生成候选权重时强制 $\sum |w_k| = 1$（四维权重实际为 3 个自由度），确保不同候选之间可在统一 `scale` 下公平对比，`scale * sum` 不会饱和溢出。

### 2.2 实现无界面配对模拟器（`simulation.h` / `simulation.cpp`）

1. **数学步数上界与固定骰序列**：
   - 红方每步必使棋子 `x + y` 至少 `+1`，蓝方至少 `-1`，双方 6 子从起点到终点的总曼哈顿步数严格小于 **80 步**；
   - 每个场景（`Scenario`）包含唯一场景 ID、`Layout redLayout`、`Layout blueLayout`、`std::array<int, 100> diceRolls` 与 `unsigned int strategySeed`；预生成 **100 步**骰子序列保证绝对走完。若任意一盘触发 100 步仍未终局，直接记为异常并报错中止，不视为和棋。
2. **三流隔离**：
   - 场景生成用独立 `layoutEngine` / `diceEngine`；对局内 AI 决策用独立 `strategyEngine`；
   - 预生成骰序列仅由 `playGame` 读取，严禁泄露给 `chooseMove`。
3. **配对评估 `runPairedMatches`**：
   - 每个场景固定跑两盘（第 1 盘 Candidate 执红 vs Opponent 执蓝；第 2 盘 Candidate 执蓝 vs Opponent 执红），使用同一初始布局和按行动步索引的同一骰子序列；
   - 场景配对得分 $s_i \in \{0.0, 0.5, 1.0\}$（两盘全胜记 `1.0`、各胜一盘记 `0.5`、全负记 `0.0`）；
   - 以“场景”为独立单元计算平均胜率 $\bar{s}$、样本标准误 $\text{SE} = \sqrt{\frac{1}{N(N-1)}\sum (s_i - \bar{s})^2}$ 及 95% 置信区间 $\bar{s} \pm 1.96 \cdot \text{SE}$。
4. **统计指标**：每盘检查非法步数（必须为 `0`），并累计决策耗时分布（平均、`P50`、`P95`、`P99`、`Max`）以及 `Hard` 模式下的 `completedDepth`、`nodes`、`budgetExhausted` 次数。

### 2.3 划分互不重叠的三套场景文件

在 `configs/experiments/` 扩展三套互不重叠的种子配置（格式：`layout_seed dice_seed strategy_seed`）：

| 场景文件 | 用途 | 建议配对数（总盘数） | 种子区间（互不重叠） |
| --- | --- | --- | --- |
| [train.txt](../configs/experiments/train.txt) | `einstein_tune` 候选粗筛 | 300 组配对（600 盘） | `1000..1299` |
| [validation.txt](../configs/experiments/validation.txt) | 基准阶梯赛、局部细化选优 | 500 组配对（1,000 盘） | `2000..2499` |
| [test.txt](../configs/experiments/test.txt) | 版本冻结后的最终独立评估 | 1,000 组配对（2,000 盘） | `3000..3999` |

> [!IMPORTANT]
> 严禁在调参选型过程中读取或提前偷看 `test.txt` 成绩；只有在 `train.txt` 和 `validation.txt` 上锁定唯一候选参数后，才允许运行一次 `test.txt` 做终测验收。

### 2.4 准备基准配置文件与命令行入口

在 `configs/` 下为各基线保存独立配置文件（供 `einstein_arena` / `einstein_tune` 读取）：
- `configs/ai_random.txt`：`strategy=RandomLegal`
- `configs/ai_easy.txt`：`strategy=Greedy` + 手工基线 `{0.45, 0.25, 0.30, 0.00, scale=1.60}`
- `configs/ai_normal_baseline.txt`：`strategy=Expectiminimax` + 手工基线 `{0.45, 0.25, 0.30, 0.00, scale=1.60}`
- `configs/ai_hard_baseline.txt`：`strategy=IterativeExpectiminimax` + 手工基线 + `max_depth=8, time_limit_ms=300`

实现 [arena_main.cpp](../apps/arena_main.cpp)（支持 `--candidate`、`--opponent`、`--suite`、`--games`、`--output`）与 [tune_main.cpp](../apps/tune_main.cpp)（支持 `--initial`、`--opponent`、`--train-suite`、`--validation-suite`、`--train-games`、`--val-games`、`--output`），统一在 Release 构建下运行：

```bash
cmake -S . -B build/train -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DEINSTEIN_BUILD_TRAINING=ON
cmake --build build/train --parallel 2
```

---

## 三、阶段 1：基准阶梯赛与耗时摸底（不调参）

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

## 四、阶段 2：`Normal` 权重轻量两段调参

200 盘对局的胜率标准误约 3%，微小扰动（`±0.05`）容易被骰子随机噪声淹没。固定 2-ply `Expectiminimax` 与 $\sum |w_k| = 1$，采用**“大跨度粗筛 → 局部细化 → 独立终测”**三步完成：

### 4.1 粗筛（`train.txt`，600 盘 / 候选）
`einstein_tune` 生成 18～24 组跨度较大的候选权重：
- `expected_progress` 取 `{0.30, 0.45, 0.60}`；
- `win_in_one` 取 `{0.20, 0.35}`；
- `material` 取 `{-0.10, 0.00, +0.10}`；
- 剩余预算 `1.0 - |expected_progress| - |win_in_one| - |material|` 分给 `threat`（过滤掉 `threat < 0.05` 的无效组合后归一化）。

每组候选在 `train.txt` 对抗混合对手池（例如 **300 盘 `ai_easy.txt` + 300 盘 `ai_normal_baseline.txt`**），选出综合得分最高的 **Top 3** 组合。

### 4.2 局部细化与验证（`validation.txt`，1,000 盘 / 候选）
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

### 4.3 独立终测（`test.txt`，2,000 盘）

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

## 五、阶段 3：`Normal` 人机 55 开体感校准

AI 互打只反映相对棋力，最终面向玩家的 `Normal` 需通过真机试玩校准到“有来有回、约 55 开”：

1. 编译运行本地终端：`./build/release/einstein_cli`；
2. 选用 `Normal` 难度，至少完整对弈 **10～20 盘**（**红方、蓝方各占一半**，覆盖手动/随机布阵），记录人类实际胜率：

| 人类实测胜率 | 判断 | 校准操作 |
| --- | --- | --- |
| **45% ～ 55%** | 达到 55 开目标 | 直接定版（保持 `noise = 0.00`） |
| **< 35%（AI 偏强）** | 2-ply 对普通玩家压迫感过强 | 保持 2-ply 搜索，**仅在 `makeAiConfig(Difficulty::Normal)` 上调 `noise`**，按 `0.03 → 0.05 → 0.08` 逐档试玩复测（已有必败步保护，不会引发离谱送子） |
| **> 65%（AI 偏弱）** | 2-ply 容易被人类看穿 | 将 `Normal` 的 `maxDepth` 微调至 `3`（配小节点上限如 `maxNodes = 250`）或复查权重是否过度保守 |

---

## 六、阶段 4：`Hard`（Botzone 竞赛级）精益求精专项流程

在把 [adapters/botzone/protocol.cpp](../adapters/botzone/protocol.cpp) 接通走子阶段并通过 [judger.cpp](../judger.cpp) 联调后，按收益从高到低依次打磨 `Hard` 引擎：

### 6.1 第一优先级：搜索热路径提速（先提高深度，再调参数）
1. 在 `searchHardMove` 内部采用**紧凑棋盘表示**（直接维护红蓝 1～6 号棋子坐标数组 `std::array<Position, 7>` 与存活掩码）和**栈上定长走法数组** `std::array<Move, 6>`，彻底消除递归树中反复拷贝 `Board` 和堆分配 `std::vector` 的开销；
2. 根部与内部走法排序（优先立即获胜、吃子、靠近目标角）；
3. 用阶段 1 的同一条 `einstein_arena` 命令复测（固定 `time_limit_ms=300`）：
   - 对比优化前后的每秒搜索节点数（NPS）与 `completedDepth` 分布（目标是开中局稳定完成 Depth 3～4，残局进入 Depth 5+ 甚至算穿终局）；
   - 验证优化后 `Hard` 对原版 `Hard`（同 300ms 时限）在 `validation.txt`（1,000 盘）上有显著胜率提升。
4. （可选进阶）若追求更高深度：加入紧凑置换表或 Star1/Star2 机会节点边界剪枝，**开启前必须在 `ai_tests.cpp` 中用无剪枝搜索做数值完全一致性回归测试**。

### 6.2 第二优先级：`Hard` 深层权重独立调参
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

### 6.3 第三优先级：Botzone 优势布阵模板池筛选
利用出发区几何特性——例如红方显示坐标 `(2,2)`（内部 `[1,1]` 格）是唯一距离目标角 `[4,4]` 仅 3 步的格位，且角落 `[0,0]` 格（对应排列第 0 位）易被阻挡、边缘两翼易灵活推进/自吃：
1. 构造 15～25 个有代表性的布局模板（涵盖“中号如 `3/4` 占 `[1,1]` 突进”、“大号 `5/6` 置前压迫”、“大小号交错护航”等思路）；
2. 在固定 `Hard` 走子引擎下，让候选布局在 `validation.txt` 的预生成骰序列上与随机布局池对打配对赛（500～1,000 盘）；
3. 选出 `test.txt` 上稳居前列的 **Top 3～5 布局模板**写入 `chooseAiLayout(Difficulty::Hard, engine)`，实战时从池中等概率抽取，避免被同一对手针对性破解。

### 6.4 第四优先级：`judger` 整盘联调与实战复盘
1. 用课程裁判 [judger.cpp](../judger.cpp) 跑 50～100 盘 `einstein_botzone` 整盘对局，确认 0 超时、0 格式错误、0 非法步；
2. 关注平台单步/全局时限，留足至少 `30%` 安全余量设置 `makeBotzoneAiConfig()` 的 `timeLimit`（例如本地 `Hard` 用 `300 ms`，Botzone 按平台时限调节）；
3. 收集 Botzone 平台实战败局，提取关键局面的棋盘与骰子注入 `ai_tests.cpp` 作为回归用例。

---

## 七、阶段 5：常量固化与实验报告收尾

1. **零外部文件依赖固化**：将经 `test.txt` 终测确认的 `Easy`、`Normal`（含校准后的 `noise`）、`Hard`（含 Botzone 专用预算与 Top 布阵模板池）参数全部写入 C++ 常量（`makeAiConfig(Difficulty)`、`makeBotzoneAiConfig()`、`chooseAiLayout(Difficulty, engine)`），保证提交的 `einstein_cli` 与 `einstein_botzone` 单二进制开箱即用；
2. **报告填报（[docs/report.md](../docs/report.md)）**：将 `data/metrics/*.csv` 中真实测得的胜率、95% 置信区间、NPS、耗时分布与人机 55 开试玩记录如实填入实验报告（未实测的数据绝不虚构）。
