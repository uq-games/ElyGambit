# 棋手结算、侵蚀面板与污染牌

在仓库根目录运行。编辑器操作使用 Epic MCP，并先核对 .uproject 和 PID。下列核验命令只读取资产。每次使用新取证目录，保留旧轮次。

## 改动入口

- 结算时钟由游戏阶段持有。最后一击保留 0.90 秒，随后按 LS_EG_Settlement 的 30 fps 标记播放。Strike、Impact、Recover 对应第 34.5、58.5、97.5 帧，编辑器实际标记用 24,000 Hz 整数时基。片段共 129 帧。空格或左键须在演出第 2.40 秒且已命中才会通过。阶段和回执决定玩法结果，棋手只负责表现。
- 触发顺序为预聚、原有 R2 闪光、R2 尾迹、Crest 尾光、R2 命中和外围爆发。飞行网格在角色出手后展开，在落点收束。受击者胸腹挂点跟随当前骨骼姿态。组件均不参与玩法碰撞。每轮收起武器，释放飞行网格与本轮特效对资源的引用。
- `CombatFX/forge_showdown.py` 用 Blender 生成两件飞行物。导入前核对 `ShowdownMeshes.json`。模型共用战斗弹体的镶嵌材质。晶面、裂纹和弧光由独立的 `Crest.ush` 绘制，`ShowdownSystems.json` 保存六套粒子系统的每层参数。修改并重新导入模型时给 Build-Flight.ps1 传入 -Showdown -MeshOnly -Mode Update -Import，避免改写共用母材质。
- `Campaign/DA_GameConfig_Default.json` 的 Balance.CorruptionTiers 调整属性，阵容增减看 LowCorruption、HighCorruption 和 DT_EnemyFormations。各档占一段等长刻度，段内线性插值，以节点标注的数值为准。点节点看预览，再点返回当前档。可按 Esc 收起。
- 侵蚀值不超过 70 时无污染，71 至 89 每次换货有 10% 概率出现一张不可购买的侵蚀之律者，90 起为 20%。整店只抽一次，命中时才选槽位。独立随机序列和被遮住的原卡跟随库存进检查点。重开面板、预览、锁店、交易、进入更高档都不重抽。锁店也可以主动刷新。降回 70 或以下会恢复原卡，其他已购位保持为空。
- 逐火之蛾卡背采用原有 紫晶版 PNG（本地 `SourceArt/UI/WanxiangAcrylic_20261019/T_UI_CardBack_FireMoth_v3.png`）。3 个旧刷图键都指向 BoardTheme/Cards 下 BC7 运行副本。RoundShop 历史资产保留原导入设置。发牌、已购、污染底纹使用同一个纹理。换货序号 StockGeneration 只在提交新货时更新，进阶或可合成状态偏金。刷新时短暂翻牌，鼠标指向单个牌位时提前亮出牌面。已购位保留牌背和状态字。
- 商店的 Q 版临时图（本地 `SourceArt/Cards/Enemies20261110/Shop/T_Card_Corruption_Chibi.png`） 为用户指定 GPT Image 生成的透明角色，脸和衣饰参考项目 原 CG（本地 `SourceArt/Cards/Enemies20261110/Revision3/Corruption_FirstMeetingCG.png`）。背景用逐火之蛾印花，未用 GPT Image 重画背景。锁、边光、人物和底图分层，角色不裁 UV。原 CG 继续供 Boss 二阶段使用。verify_showdown.py 核对三份源图和 UE 导入记录，文件一致性不代表已获外部分发许可。

## 资产与实机复测

先启动渲染模式的本项目编辑器并开启官方 MCP，串行读取数据、序列、控件和粒子。以下为 PowerShell 7 示例。

```powershell
$ErrorActionPreference = "Stop"
$dest = Join-Path $PWD ("Saved/UE59/DuelReview/" + (Get-Date -Format "yyyyMMdd-HHmmss"))
$verify = New-Item -ItemType Directory "$dest/Data"
$fx = "./Scripts/Build/Presentation/CombatFX"
& ./Scripts/UnrealMCP/check_connection.ps1
& ./Scripts/Build/Campaign/Sync-Campaign.ps1 -Mode Verify *> "$verify/campaign.txt"
& ./Scripts/Build/Presentation/Sync-Cues.ps1 -Mode Verify *> "$verify/cues.txt"
& ./Scripts/Build/Presentation/Sync-Settlement.ps1 -Mode Verify -Receipt "$verify/Sequence.json"
& ./Scripts/Build/Presentation/Board/Build-UI.ps1 -Mode Verify
& ./Scripts/Build/Presentation/Board/Sync-Board.ps1 -Mode Verify -Receipt "$verify/Widgets.json"
& "$fx/Build-Flight.ps1" -Showdown -Mode Verify
& "$fx/Build-Materials.ps1" -Collection Showdown -Mode Verify
& "$fx/Build-Systems.ps1" -Collection Showdown -Mode Verify -Plan "$fx/ShowdownSystems.json"
```

关闭本次核验专用编辑器后，在同一 PowerShell 会话运行。图像分析需要 Pillow、NumPy、OpenCV 和 Windows Consolas 字体。

```powershell
& ./Scripts/Build/Test-UE59.ps1 -OutputDirectory "$dest/Checks" *> "$dest/checks.txt"
python Scripts/Build/release_gate.py $dest
if ($LASTEXITCODE) { throw "Build gate" }
& ./Scripts/Build/Test-CampaignPIE.ps1 -Scenario Showdown -Measure -OutputDirectory "$dest/Showdown"
python Scripts/Build/Presentation/Board/review_showdown.py "$dest/Showdown" --strict
if ($LASTEXITCODE) { throw "Visual regression" }
python Scripts/Build/profile_release.py "$dest/Showdown" --mode capture --strict
if ($LASTEXITCODE) { throw "Capture gate" }
& ./Scripts/Build/Test-CampaignPIE.ps1 -Scenario Natural -Route Unity -TimingOnly -OutputDirectory "$dest/Timing"
python Scripts/Build/profile_release.py "$dest/Timing" --mode timing --strict
if ($LASTEXITCODE) { throw "Timing gate" }
```

- 受控 Showdown 发起五场短战斗，经战斗结算进入演出。五次命中、三种跳过、五次入账。第一场与第五场分别记录失败和胜利。面板五组、商店六组，另加胜败各五组，每组取五张 1080p 原图，共 105 张。固定种子 110500 在 80 点时前六次刷新未命中，第七次抽到，测完拒购、拒拖和胜利净化后买入恢复的卡。概率分布另见 PollutionProbabilityPerShop。
- `Sheets` 保存完整画面，`Close` 保存原尺寸裁片。量测使用当前机位下的固定像素窗口，检查锁店点击时原图有没有被遮挡、绿光和进度水纹有无流动、消散后是否重现旧击杀柱。视觉自审仍要检查人物贴合、接缝、明暗层级。调整机位或 HUD 后需重新量取窗口。可传 `--out` 单独保存复测结果。
- 独立 Timing 运行不截图。每一段结算都核对平均帧率、最大帧时、调度和项目包事件。不可把截图读回耗时计为纯渲染耗时，也不可据此宣称独立包性能。

## 选印、长按确认与棋盘铭刻

- 选择窗保留两条输入途径。选中后点确认，或连续按住 0.85 秒。按满后锁住当前奖励编号和修订号，收光 0.22 秒后仅提交一次。提前移出会取消长按。提交前再次检查列表修订号，拒绝重复领取。组合图的位置和取样区间来自 `SignetGroups.json`，实际效果与是否满足羁绊条件由玩法数据决定。
- 所有有效领取都在返回备战后落一次印。位置取中立行，优先避开炮台和敌军前排，留出悬浮英桀头顶等级牌的高度。音效为 `StigmaConfirm`、`StigmaLand`，快捷栏只点亮新图标。铭刻的色彩与图案编号查 `Cues.json` 的 `enamel`。常驻状态由角色和当前对局持有，通知本身不参与伤害、领取与计时判定。
- 先确认 Epic MCP 连接此项目，逐个执行下方只读命令。编排与验证脚本按对应资产范围调用 `list_toolsets`、`describe_toolsets` 和 `call_tool`。更新时仅对需改的条目使用 Update。改动系统图后需等编译完成，重新打开编辑器再读包。旧图里的白色曲线也可让 Color 绑定检查通过，故还要在 PIE 中核对三色和透明通道。

```powershell
$b = "./Scripts/Build/Presentation/Board"
$fx = "./Scripts/Build/Presentation/CombatFX"
& "$b/Build-UI.ps1" -Mode Verify -Only Cartouche
& "$b/Build-SignetArt.ps1" -Mode Verify
& "$b/Sync-Signets.ps1" -Mode Verify
& "$fx/Build-Materials.ps1" -Collection Signets -Mode Verify
& "$fx/Build-Systems.ps1" -Collection Signets -Mode Verify -Plan "$fx/Signets.json"
python Scripts/Build/verify_signets.py
```

按上文完成数据校验与双目标编译，再运行图形测试。每个场景使用未占用的输出目录。开发用测试配置与粒子模拟缓存读回只存在于编辑器测试模块。

```powershell
foreach ($scene in 'Etchings','Echoes') {
    & ./Scripts/Build/Test-CampaignPIE.ps1 -Scenario $scene -Measure -OutputDirectory "$dest/$scene"
    python Scripts/Build/profile_release.py "$dest/$scene" --mode capture --strict
    if ($LASTEXITCODE) {throw "Failed $scene"}
}
python Scripts/Build/review_signets.py "$dest/Etchings" "$dest/Echoes"
```

- `Etchings` 通过正式部署和抽取构造可复测的选项。20 份奖励共 350 次窗口取样，覆盖点击、长按、确认收光、快捷栏和落印。每次落印从运行中的组件取一帧模拟缓存，判断三层所有粒子是否与通知所选图案一致。
- `Echoes` 部署樱、阿波尼亚和帕朵，受控触发七种被动，另有十三种单项通知。140 次窗口取样。每种系统第一次出现时，将粒子颜色与最近三个游戏帧内记录到的实际入参核对。自动检查生命期、回合释放、护盾受击、戒律换人、螺旋 3→2→1、无限叠层和死亡后清理。
- `signets.json` 记录原帧编号、各帧时间、组件计数与每层实际值。`Sheets` 保留全幅，`Inspect` 与 `Details` 给出原比例裁片。`review_imprints.py` 使用 `--center-y` 传入该轮第三帧的实测落印中心高度，按固定 1080p 视角检查 190 对图案的灰度相关和 100 帧血条安全距离。遮挡、眼部构图、过曝及光尘动态仍需逐帧看图。
- 当前 1920×1080 受控构图用 y=392，首轮历史取样为 y=550。跟随 `Test-CampaignPIE.ps1 -Scenario Etchings` 自动执行 `--strict`。逐度核对顺时针长按环，27° 余量涵盖输入到实际渲染帧的相位差。取右栏各图标半径 31 至 35 像素的外圈，新增图标第三帧需比首尾至少亮 15 个灰阶，旧图标变化不超过 10。头像两侧留白、闪光、灰度相关性和血条包围框均用相同取样位置。检查细项见 `SealReview.json` 的 `regressions`。改版布局时先以完整原帧确认取样位置，再重新做对照。独立负例运行 `python Scripts/Build/test_imprints.py`。
- `verify_signets.py` 从每项授予的 AbilitySet 检查 SourceTag、Trigger 和正式通知，检查材质实例、控件、组合立绘与声音包。五个时间点还要逐项落在目标点后的两帧 30 Hz 时间窗内。源图散列都不同但因卡顿漏过起效过程的连拍也会失败。

## 手牌溢出提示

WBP_BoardHUD 的 Overflow 与 HandCount 位于同一行，警告文字采用独立的 BP_Text_HandOverflow 和深色描边。Sync-Board.ps1 校验两者共用的手牌区域、警告位置与字体。更新不写入警告内容或可见性。它们由 UEGHandViewModel 根据经济系统的出售预览产生。使用 Retry 让玩家购买并保留两张手牌，再选「因你而在的故事」取得九张赠卡。核对 11 / 10、实际将出售的最右侧卡牌、返还值、计数间距与卡面上沿。
