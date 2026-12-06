# Botzone 入口

`einstein_botzone` 每次从标准输入读取一行课程裁判的 JSON 请求。布阵请求返回 1～6 的排列，走子请求调用 Hard AI，返回起点和终点的行列坐标。协议错误写入标准错误流。

在项目根目录执行以下命令，使用系统的 C++17 编译器、CMake、Ninja 和 JsonCpp 开发包构建 Bot、裁判和测试。

```bash
cmake -S . -B build/bot -G Ninja -DCMAKE_BUILD_TYPE=Release -DEINSTEIN_BUILD_BOTZONE=ON -DBUILD_TESTING=ON
cmake --build build/bot --target all judger --parallel 2
ctest --test-dir build/bot --output-on-failure --no-tests=error
```

只跑协议测试时可加 `-R '^botzone$'`。也可以将样例直接交给 Bot，检查它实际写出的单行 JSON。

```bash
./build/bot/einstein_botzone < tests/fixtures/botzone_layout.json
./build/bot/einstein_botzone < tests/fixtures/botzone_move_red_first.json
```

其他样例包括蓝方缺号选子、红方一步获胜和蓝方一步获胜。见[请求样例目录](../../tests/fixtures/)和[开发与联调规划](../../docs/botzone_plan.md)。

## 用课程裁判跑整盘

在项目根目录运行。联调脚本使用 Python 3.7 或更新版本，只需标准库。第一条命令验证布局编号、固定骰子选子和错误判罚，第二条让同一 Bot 分执红蓝连续打 50 盘。

```bash
python3 scripts/judger_match.py --check
python3 scripts/judger_match.py --games 50
```

开启 Botzone 和测试且 CMake 找到 Python 时，第一组用例也会随 CTest 的 `botzone_judger` 运行。批量对局默认常规回合限时 1 秒（每个 Bot 首回合自动放宽至 2 倍即 2 秒，对应平台 1 秒 / 256 MB 限制），可用 `--timeout` 调整常规回合上限。每批运行都会打印一个新的 `build/bot/matches/run-…` 目录，已有日志会保留。每盘文件包含裁判请求、双方响应、骰子序列、走子耗时和最终裁决。出现异常时脚本返回非零并保留已取得的帧。全部完赛后，`summary.json` 汇总胜局数和走子耗时的 P95、P99、最大值，耗时包含 Bot 进程启动及通信。

将保存的单盘文件直接送回裁判，可以使用当时的骰子和走法重放终局。将下面路径中的 `run-XXX` 换成本次运行打印的目录名。

```bash
./build/bot/judger < build/bot/matches/run-XXX/game-001.json
```
