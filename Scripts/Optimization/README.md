# 优化与回归入口

UE 5.9 / Windows PowerShell。脚本从自身位置解析项目目录，不创建旧 MCP 服务，不修改正式资产。

## 战斗帧时间

使用 Win64 Development Editor 的 `UnrealEditor.exe` 启动当前 `ElyGambit.uproject`，追加以下参数。每次测试指定新的输出目录。

```text
/Game/Assets/Maps/Gameplay/L_ElysianBoard_7x7 -game -d3d12 -windowed -ResX=1280 -ResY=720 -EGProfile -EGProfileExit -EGProfileScenario=combat -EGProfileSeed=27787 -EGBalanceSeed=27787 -EGProfileSeconds=20 -EGProfileCleanTiming -EGProfilePrepareSeconds=6 -EGProfileOutput=H:/UE5/ElyGambit/Saved/Perf1212/Timing
```

探针通过普通部署进入战斗，临时提高生命、关掉帧率上限和垂直同步，开战 8 秒后采样。`-EGProfilePrepareSeconds` 从准备就绪时开始计时，范围 0 至 10 秒，默认 0。`-EGProfileCleanTiming` 跳过截图、DXGI 采样和纹理清单，仍输出帧时间和引擎 CSV。省略该开关可保留原有诊断，但采样开头可能出现截图或清单造成的卡顿。对照两次采样时保持这些选项、构建、画质、阵容、显存压力和后台负载一致。

```powershell
& .\Scripts\Optimization\Measure-CombatFrames.ps1 -Directory Saved/Perf1212/Timing | Format-List
```

统计脚本默认使用 `frames.csv` 全部帧计算总帧数除以总耗时、帧时间中位数、第 95 和 99 百分位、最大值及超过 60 FPS 和 30 FPS 单帧预算、50 和 100 毫秒的帧数。百分位按最近秩计算。可加 `-FirstSeconds 20` 查看前 20 秒，保留跨越截止点的整帧，时长不足时报错。探针提高生命值仍可能触发加时、结算与下一轮备战，长采样要核对阶段。用 `engine.csv` 区分 GPU 与游戏线程耗时，核对显存预算及用量。不要把受控战斗结果外推到完整战役。

使用 `-EGProfileExit` 时，采样结束后至少等待 5 秒，异步包未完成时继续等待，最多等 120 秒。超时将记录错误并请求非零退出。检查退出状态与日志后再采信结果。

如需增加开局参战人数，可在上述 combat 命令中追加 `-EGProfileFullTeam`。开发探针在发完开局手牌后临时增加 100 金币，将人口下限设为普通第五关的上限，再按商店槽位顺序购买能直接部署的新英雄。交易和占位走常规接口，不合成已有英雄。最多尝试 12 次购买或刷新，无法补齐则报错终止。检查日志中的 `EGProfileTeam bought` 和 `frames.csv` 的 `combat_units`，不要将这组结果与普通开局混算。该选项只改变显式开启探针的测试局，不代表自然第五关。

## 离线检查

先正常关闭本项目的编辑器；脚本检测到编辑器后会拒绝并行编译或测试。

```powershell
& .\Scripts\Optimization\Run-Checks.ps1 -Steps Build
& .\Scripts\Optimization\Run-Checks.ps1 -Steps Tests -Tests 'ElyGambit.RunOptimization'
& .\Scripts\Optimization\Run-Checks.ps1 -Steps Build,Tests,Cook -OutputDirectory 'H:\UE5\ElyGambit\Saved\Optimization\Current'
& .\Scripts\Optimization\Run-Checks.ps1 -Steps Package
```

Build 检查 Editor 和 Game 两个目标。Tests 导出自动化 JSON、日志和 `checks.json`；自动化使用真实 RHI，但不等价于正常 PIE、真实鼠标或视觉验收。Cook/Package 需要额外磁盘空间；输出目录不要覆盖需要保留的历史证据。

2026-11-15 起，Tests 同时核对本次生成的 `Automation/index.json`，不能仅以 UE 退出码 0 判成功。任何失败、未完成、空报告、早于本次执行的旧报告或未命中的请求过滤器都会拒绝 PASS。多个过滤器以 `+` 分隔；支持 UE 的子串、`^` / `$` 锚定和 `StartsWith:` 规则。使用 `Group:` 时另传 `-ExpectedTestFilters` 列出明确预期的用例名或前缀，避免根据外部编辑器设置猜测组成员。

纯逻辑/生命周期检查可显式加 `-NullRHI`；报告会记录此标志，它不能证明布局、渲染、音画或性能。图形用例仍使用默认真实 RHI。报告判定本身可以独立验证：

```powershell
& .\Scripts\Optimization\Test-AutomationOutcome.ps1 -OutputDirectory 'Saved\AutomationGateChecks'
```

建议先跑本次专项：RunOptimization、CombatOptimization、UI.Optimization、Assets、Editor、PresentationOptimization；再运行相关既有 Board、Monsters、技能、Resources 和拖放生命周期回归。不能删除有效断言只为测试变绿。

## 已有编辑器与官方 MCP

```powershell
& .\Scripts\UnrealMCP\check_connection.ps1
& .\Scripts\Optimization\Invoke-UnrealMcp.ps1 -Action List
& .\Scripts\Optimization\Invoke-UnrealMcp.ps1 -Action Describe -Toolset 'AutomationTestToolset.AutomationTestToolset'
```

Call 仅使用 List / Describe 实际返回的完整工具集名称和工具名。`ArgumentsJson` 为该工具声明的参数；所有编辑器调用串行。此客户端验证 8000 监听归属于当前项目的 UnrealEditor。

## 性能证据

现有 `-EGProfile` 为显式 Development 探针；可加 `-EGProfileSeed=20261028` 固定商店与开局抽牌种子（普通局不受影响）。固定分辨率、质量、阵容及采集区间后，使用 CSV、Unreal Insights、Memory Insights 和 GPU/RDG 信息比较。探针 combat 场景会修改临时生命值；随机开局阵容不同的两次采样不能用于宣称百分比提升。首次加载、稳定战斗与满棋盘分别记录。

本轮备份与结果：`Saved/DeepOptimization20261028-1111/`。源码备份带 SHA-256；不用 Git HEAD 代替用户已有未提交内容的任务基线。

### 回合切换与长帧定位

用 `-EGProfileSeconds=48` 可继续记录到下一次准备阶段和部分定时垃圾回收。事件出现时间仍取决于这局的实际进度。总帧率与慢帧数以 `Measure-CombatFrames.ps1` 和 `frames.csv` 为准。离线脚本 `measure_combat_stalls.py` 读取相同目录下的 UE `engine.csv`，从末尾的完整表头提取后出现的计时项，如垃圾回收。缺少计时项时显示未记录。各线程并行执行，耗时不能直接相加，引擎记录的帧耗时也可能在下一行才体现当前工作。

```powershell
python Scripts/Optimization/measure_combat_stalls.py Saved/Perf1212Stage/StageBase Saved/Perf1212Stage/StageAfter --start 35
```

另加 `-EGProfileLogSyncLoads` 可在探针采样期间输出 `EGProfileSyncLoad`，记录游戏线程同步请求的包名和相对秒数。记录来自进程级委托，适合单独运行的 `-game`。请求记录本身不证明耗时或磁盘读取。只在诊断时打开，避免日志干扰计时。

### 60 FPS 与开局测量

- 追加 `-EGProfileKeepFrameLimit` 保留游戏原本的限帧与垂直同步设置。查看日志中的 `EGProfile active t.MaxFPS`，不要同时传 `-EGUncapped`。默认性能探针仍会解除限帧。
- 追加 `-EGProfileNormalHealth` 让 combat 场景使用正常生命值，开战后首次 Tick 即记录，不等待 8 秒。日志 `EGProfileNormalHealth` 含阶段切换的帧号。仍由探针部署，不能代替人工整局。此参数可以与 `-EGProfileFullTeam` 合用。
- 使用 `Measure-CombatFrames.ps1` 读取 `AverageFPS`、`P99Ms`、`MaxMs`、`Over20Ms`、`Over50Ms`。限帧时 16.666667 ms 就已略大于严格的 1000/60，保留 `Over60FpsBudget` 供精确检查，避免将它单独解释为掉帧数。
- `measure_combat_stalls.py` 会读取 `EGStage/GameThread` 列。Commit 是换关总时间，包含清理、状态切换、生成、商店和准备收尾，不要重复加总。

使用 `./Scripts/Optimization/Measure-CombatFrames.ps1 -Directory Saved/Perf1212GC/CapNormalFinal -FirstCombat` 只统计首次交战。目录中必须有同一轮的 `frames.csv` 和 `run.log`。脚本要求 `-EGProfileNormalHealth` 记录从第 0 帧的战斗开始，至第一关结算前一帧结束。不能和 `-FirstSeconds` 同用。
