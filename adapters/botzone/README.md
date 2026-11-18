# Botzone 入口

在项目根目录配置时加 `-DEINSTEIN_BUILD_BOTZONE=ON`，编译目标为 `einstein_botzone`。可用 `./build/bot/einstein_botzone < tests/fixtures/botzone_layout.json` 检查顺序布阵（构建目录取 `build/bot`）。当前入口处理一行布局请求。走子请求的字段、行列换算、共用 AI 和裁判联调步骤见 [协议规划](../../outline.md#8-botzone-接口预留)。
