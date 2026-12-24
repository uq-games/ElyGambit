# Win64 试玩包

Windows 64 位，UE 5.9，默认版本 `1.0.0-ue59-final`。在工程根目录用 PowerShell 7 运行。默认引擎为 `G:\Program Files\Epic Games\UE_5.9`。可用 `-EngineRoot`、`-OutputRoot` 和 `-Version` 明确指定，版本须与 `Config/DefaultGame.ini` 一致。

## 构建前

先完成双目标和关卡回归，关闭本项目编辑器。预留 Cook、Stage、Archive、ZIP 和独立解压目录的空间。首次使用先安装 [LivePatch 的校验依赖](../LivePatch/README.md)。下列检查以源码、正式数据和源资产为准。

```powershell
python Scripts/Release/runtime_assets.py
python Scripts/Release/test_release.py -v
python Scripts/Release/test_measure_player.py -v
python Scripts/LivePatch/livepatch.py verify
```

`RequiredRuntimeAssets.json` 记录必需的 IoStore 包名。只有新增、退役或改名得到确认后，才从源资产运行 `python Scripts/Release/runtime_assets.py --write` 并审阅差异。清单覆盖主数据目录、GameplayCue 通知、配置中的软引用及特效、UI 等运行资源集。容器索引只能证明列出项存在。间接引用、蓝图初始化、签名验证、动画、声音和实际播放另行检查。

## 全流程证据

对 Unity、Story、OriginFlower 三局分别运行 `Scripts/Build/Test-CampaignPIE.ps1 -Scenario Natural -Route <路线名> -TimingOnly`，另跑 `-Scenario Retry -Route OriginFlower -TimingOnly`。各次使用独立的输出文件夹和固定的测试种子 110500。每个目录执行 `python Scripts/Build/profile_release.py <目录> --mode timing --strict`。随后核对原始记录并汇总，令 `$runs` 指向包含四个结果子目录的目录。

```powershell
python Scripts/Release/review_runs.py --Unity "$runs/Unity" --Story "$runs/Story" --OriginFlower "$runs/OriginFlower" --Retry "$runs/Retry" --report "$runs/Routes.json" --summary "$runs/Timing.json"
```

可选的 `--summary` 会按逐帧间隔重新计算四局合在一起的 FPS 和 P99，单列每段结算及超过 60 ms 的备战、战斗和结算帧。

重试用例首次选 Story，利用游戏内出售操作造成终局失败。确认第六关检查点恢复后改选 OriginFlower，再次进入第七关。四次都要验证影片、结算命中、领取事务、重开和返回庭院。抓图与计时在不同的运行中进行。

### 终局可读性回归

三条路线分别运行一次带图复测。用例只在编辑器里观察实际 GameplayCue、Slate 字形和展示中的 Boss 面板。它会检查各序列的五个时刻，记录 `NumberBounds.csv` 与 `NumberReview.json`，并在 `automation.log` 末尾输出 `EG boss readout`。以下例子复测同心路线。九人局和人律路线分别把 Unity 换为 Story 和 OriginFlower。

```powershell
& ./Scripts/Build/Test-CampaignPIE.ps1 -Scenario Natural -Route Unity -Measure -ActionReview -OutputDirectory Saved/UE59/ActionUnity
python Scripts/Build/review_numbers.py Saved/UE59/ActionUnity --strict
```

相交率以交集面积除以较小的跳字矩形面积。矩形包括描边、阴影和旋转余量，会高估实际字形覆盖。两条记录透明度均不低于 0.5 时，达到 25% 就判失败。单独保留淡出期相交与轻微接触。还要检查每帧的显示顺序、标识唯一和取样时长。Boss 阶段文字与生命面板使用实时几何，要求有有效样本并且接触为 0。连拍记录不能用于无图计时。

## 打包与玩家验证

```powershell
$out = 'H:\UE5\ElyGambitReleases\1.0.0-ue59-final'
& ./Scripts/Release/Build-Release.ps1 -Action Build -OutputRoot $out
```

每次使用新的输出目录。脚本通过 UAT 执行 Win64 Shipping 构建、Cook、暂存、Pak 与 IoStore、打包和归档。它会记录参数、输入校验值、实际使用的引擎版本、退出码、日志以及 Cook 错误和警告。若指定 `-ReuseCookedDirectory`，仅供诊断暂存问题，Finalize 会拒绝这类产物。

玩家解压后双击最外层的 `ElyGambit.exe`。开发复测以下列命令运行完全相同的启动器，使用独立用户目录，保留外部时间戳。先核对容器及非 UFS 文件，再做第一局冷启动。

```powershell
$player = Join-Path $out 'Archive/Windows'
$utoc = Get-ChildItem "$player/ElyGambit/Content/Paks" -Filter 'ElyGambit-*.utoc'
& ./Scripts/Release/Test-ReleaseAssets.ps1 -ContainerPath $utoc.FullName -ReportPath "$out/asset-preflight.json" -VerifyPatch -VerifyPackages
python Scripts/Release/check_release.py --player $player --report "$out/staged.json"
```

`-VerifyPackages` 会读取同目录的 global.utoc，用 UnrealPak IoStore -Describe 核对完整包名，逐字对照 UFS 暂存清单，并运行同名 Pak 的 -Verify。目录索引复用相同文件名时可能显示不同的大小写，报告单列这些路径，包头和 UFS 都要求大小写完全一致。

`-VerifyPatch` 从同名 Pak 提取正式和演示通道的两套基线与公钥至报告旁的 .channel 目录。仅允许这四份输入，逐一与已验签源文件比对 SHA-256，并检查两个通道使用不同的公钥。

检测期间使用正常玩家输入。脚本只启动游戏并等候退出，不向游戏写入回合、种子或操作。第一局用窗口化 D3D12 1920×1080，保持窗口不变。通过商店和拖放组队，按顺序经历七关、两次选印和终局抉择，看完终局演出，胜利后返回庭院并正常退出。其他游戏或编辑器实例会干扰测量，请分开运行。每次测量使用新目录。

```powershell
$proof = Join-Path $out 'Cold'
& ./Scripts/Release/Play-Release.ps1 -PlayerRoot $player -OutputDirectory $proof
python Scripts/Release/measure_player.py $proof
```

`launch.json` 记录启动器和实际 Shipping 子进程的路径、参数、PID、启动/退出时刻、退出码与二进制 SHA-256。`-EGMeasure` 仅在本次运行开启，逐帧 CSV 存在 `Profile/Saved/Performance`。`player.json` 保留起点到庭院、开场到可操作棋盘、首战和整局指标。开场到棋盘包含入场演出，庭院等待操作另计。冷启表示新进程和空游戏用户目录，未清操作系统文件缓存和驱动缓存。时间取游戏线程连续采样间隔，分位数取升序第 ceil(0.99 N) 帧，无截图或去除长帧。不同于 GPU 执行时间与显示器呈现间隔。

UE 关闭 STATS 时，贴图超池读数记为 null。另验流送保持开启、每帧显存使用与预算、降级量，以及每 0.5 秒的保守容量估算。该估算从最小池容量扣预留后再减 RHI 流送占用峰值和全部可流送对象满 LOD 的峰值，允许重复计入以保守判断。报告中单列编辑器实测的超池帧数和日志告警。

试用、撤销和持久化设置另开两个会话。先切换并让试用超时，核对还原。再应用另一设置，点保留后退出。第二次打开设置核对并正常退出。两次都不强制分辨率。

```powershell
& ./Scripts/Release/Play-Release.ps1 -PlayerRoot $player -OutputDirectory "$out/Display" -Scenario Display
& ./Scripts/Release/Play-Release.ps1 -PlayerRoot $player -OutputDirectory "$out/Reopen" -Scenario ResumeDisplay -ReuseProfile "$out/Display/Profile"
```

核对 `PlayerReadme.txt` 的操作说明，复制为玩家目录下的 `运行说明.txt`。按实测范围写同目录的 `版本说明.txt`。记录尚未覆盖的表现、设备或发行权限边界，勿将本地试玩视为已获公开发行许可。

## 成品核对

```powershell
& ./Scripts/Release/Build-Release.ps1 -Action Finalize -OutputRoot $out
$zip = Join-Path $out 'ElyGambit-1.0.0-ue59-final-Win64.zip'
python Scripts/Release/check_release.py --zip $zip --extract "$out/Play" --report "$out/unpacked.json"
```

Finalize 重新确认完整 Cook、配置版本、输入、IoStore 索引、运行库、三段影片、字体和素材说明。包内含 KawaiiPhysics 及 OpenSSL 许可、`RELEASE-METADATA.json` 和逐文件 SHA-256，ZIP 另附校验值。调试符号、日志和本地存档不进入玩家 ZIP。独立复核会读回 ZIP、解压、逐文件重算并对比原始非 UFS 素材。最后从新解压目录再次双击启动，复验关键流程。保留失败日志和原始输出。
