# 战斗表现的资产与实播校验

UE 5.9。以下命令从项目根目录用 PowerShell 7 运行。离线检查与接触表依赖 Python、NumPy、Pillow、OpenCV。重算冰弓几何场还需 SciPy。编辑器内的读取和写入走 Epic MCP。先确认实例、项目和进程号，同一时刻只运行一条编辑器命令。修改结构体或模块后先重新编译 Editor。

## 哪一层决定什么

| 数据 | 用途 |
| --- | --- |
| `../Cues.json` | GameplayTag 到通知蓝图、发射原点、跟随、状态、半径和寿命的映射。用 `../Sync-Cues.ps1` 读写蓝图。 |
| `Systems.json` | 系统包、发射器、材质实例、时间和分层样式。每个 key 代表一个表现用途。新增层要给独立名称。 |
| `../../Campaign/Catalog.json` | 实际播报事件、单位表现资料和动画部件。旧资源备选表 Effects 仅 Glide 用于人律滑行。 |
| `*.ush` | 材质图中 Custom 节点的源码。编译前由官方工具写进母材质。改文本后要同步材质包。 |
| `Build-Serpent.ps1` | 巨蛇的私有骨骼表面，3 张原纹理按网格槽位 02、01、Weapon 绑定。离场参数由部件时间采样。 |

武器挂点按网格和槽位解析。弹道用 User.Flight 定向，枪口补偿在权威命中时归零。链电的 User.BeamOffset 连向受击者。地面圈使用真实半径与投影，超时、技能打断和状态删除沿用战斗对象及 GameplayCue 生命周期。表现不生成伤害。

Niagara 的输入引脚、编译状态和渲染器绑定需分别核对。Build-Systems.ps1 在保存与冷读时检查 bBindingExistsOnSource，自动化 NiagaraSpriteAxes 从正式 GameplayCue 类默认对象读取各层编译数据。shafts.py 以 1080p 原图测亮区主轴与相邻帧位移的夹角，反向用例另查箭尖在飞行轴上的位置。遮挡会影响轮廓，仍需检查角色部件、手部和整段接触表。

## 弹体建模、材质与绑定

`forge_projectiles.py` 在全新的 Blender 后台进程里按厘米建模，逐件输出一份 FBX。下例只在 Saved 下重建。使用独立目录可以检查网格、切面和轴向，再按件替换正式源文件。相同几何重新导出的 FBX 也可能因时间戳等元数据产生不同散列。

```powershell
$fx = "Scripts/Build/Presentation/CombatFX"
$work = Join-Path $PWD ("Saved/FlightArt/" + (Get-Date -Format "yyyyMMdd-HHmmss"))
& blender -b --factory-startup --python-exit-code 1 -P "$fx/forge_projectiles.py" -- "$work/FBX" "$work/Review"
```

- 当前场景在 `SourceArt/Weapons/Derived/ElyGambit_Channels.blend`。初版改形前的对照保存在同目录的 `ElyGambit_Flight.blend`，重建时打开 `Review/ElyGambit_Flight.blend` 核对造型。命令尾部加 `--render` 可生成 Casting.png。geometry.json 留存烘焙前的顶点、三角和每面材质编码。运行时的材质由引擎决定。对要发布的道具，将对应 FBX 放到 `SourceArt/Weapons/Derived/Flight`，用 Review/props.json 的对应条目更新 Flight.json。保留 LOD0 的每个切面，导入脚本会停用 Nanite，检查单槽 Inlay、三轴尺寸、三角形数和材质引用。
- FBX 的 +X 指向前，UV0 把每片表面的 sRGB 和增亮等级压在 9 位 U 与 8 位 V 中。局部 YZ 截面和视线决定反光位置。共享不透明母材质 `M_EG_FlightInlay` 从组件自定义数据的前 4 个浮点数读取反光颜色和宽度。宽度为零时只强化晶面边缘。
- 确认 Cues.json 中 `origin=Flight`，设置 `flightMesh`、`spinDegreesPerSecond`、`bSpinInPlane`、`inlay`。炮弹绕局部 X 旋转，环刃绕局部 Z 旋转。定点弹道的 `arcLift` 可额外抬高中段，单位为厘米，两端偏移为零。表现组件隶属同一个 Niagara 拥有者，不参与碰撞、导航或网络判定。预热取自实际的 Cue 引用。只改颜色和旋转时不必重导网格。
- 宽翼弹体可设 `bankLimitDegrees`（0 至 45 度）。局部 X 仍然沿轨迹切线，局部 Z 以镜头方向在切线法平面的投影为中线，围绕中线按指定角速度左右侧倾。正对镜头时使用原始切线朝向，避免叉乘退化。值为 0 时连续自转。面内旋转的星币与双月环刃禁用该设置。
- `distinct_flights` 另查飞行层的材质、图形和实际着色分支，调色或改速度不会让相同外形过关。
- `Prism.ush` 的式样 1 通过 Motion.x 选取分叉方式。0 为短尾，1 到 5 依次为花叶、交叉缎带、分段菱形、鳐翼涟漪和单侧折羽。式样 13 区分高频曳光、侵蚀刺、火舌与双侧排气。29 至 31 对应弦音、彩墨和金丝。它们共用时序、抗锯齿和曝光计算。
- 修改主材质源文件 FlightInlay.ush 后，执行 Update 即可重编。显式加 `-Import` 才按散列导入 FBX 并替换选中的项目网格。以下示例仅选择主炮，材质改动则会影响所有使用者。
- 保留 16 件各自的剪影。平射与蓄力分别用卷瓣和镂空心锁，飞羽、星鳐和灵蛇保持缓慢翻转，连射用细螺纹弹，重炮有钟盘和冷却片。暗釉使用低增亮等级，亮芯沿可见切面收窄。
- `FlightProfiles` 自动化从正式通知读取编辑器 LOD0，按真实宽高比等长投影到 192² 像素网格，校验单面三个 UV 落在同一色阶、整件至少六种色阶、40 到 1,500 三角面。比较每对实心区域的交并比，超过 0.65 会报错。相同模型的自比必须为 1。剪影只用于筛查轮廓重复，尾迹或战场遮挡仍要在实机检查。
- 全量离线审计按 Flight.json 的 SHA-256 核对项目本地的交付 FBX。保存关卡、脚本或截图不能代替对源文件的保存。

```powershell
& "$fx/Build-Flight.ps1" -Mode Update -Only "Hero.VillV.Cannon" -Import
& "$fx/../Sync-Cues.ps1" -Mode Update -Only "GameplayCue.Hero.VillV.Cannon"
& "$fx/Build-Flight.ps1" -Mode Verify
```

`Sync-Board.ps1` 从当前关卡核对 7×7 棋盘的原点、格宽、地板网格与真实材质覆盖。改 Porcelain.ush 后在正式游戏地图上用 `-Mode Update` 同步到独立地板材质。地表调整不修改棋盘坐标、寻路、相机或原场景的材质包。

## 同一个战斗计时器，四类表现

`origin=Flight` 选择实际攻击的计时来源。`shotPath` 决定用什么动作表现这段时间。未声明时走 Ballistic，沿原有轨迹采样方向和位置。三种展开效果都用真正的网格、同一时刻的目标位置和对应的 Niagara 辅层。造型、动作曲线和落点反馈分开校验。

| shotPath | 起点和方向 | 命中时 |
| --- | --- | --- |
| Skyfall | 当前目标瞄准点上方 spanLimit 厘米，沿负 Z 分段下击 | 放射状分叉和琥珀碎屑 |
| Paint | 施放者脚下，底面离地 5 厘米。锁定地面法线，颜料向目标脚下铺展 | 三色晕染与飞溅 |
| Chord | 释放那一刻轮到的枪口，先快速起弦再延伸 | 五线谱片段和跳动音符 |

- 展开长度受 spanLimit 限制。模型沿本地 X 伸展，前缘接近目标时最远保留 2.5 格的可见段。绘制期间不改变战斗对象的位置、射程、伤害、时刻或目标。
- 单体有效命中才发送 `ObserveContact` 通知。没有绑定的普通攻击无需额外资源。命中后立即解绑，`contactHold` 决定余光时长。此时系统只保留瞬态表现组件，切回合清场。命中地面响应使用同一 GCN 的 `contactSystem` 强引用，随战前资源一起预热。有效命中包括实际消耗护盾或屏障。未命中、失去目标和提前销毁没有落点。
- 修改展开表现时同步 `Systems.json` 的 Projectile 与 Contact 两项、`Cues.json` 的 Projectile 以及对应 GCN。重导指定网格可用 `Build-Flight.ps1 -Mode Update -Import -MeshOnly -Only Hero.Eden.Projectile`，此模式仅验证共享材质。命中期间系统由发布者管理。请使命中系统最长一层的延迟与寿命之和小于等于 contactHold。
- Prism 与 Canvas 各在第一次实际命中之后额外采五帧。`strokes.py` 核对命中间隔、模型方向、可见长度、收尾宽度、起点与落点坐标及地面系统身份。`coverage.json` 中的 `stroke` 保存上述数据。校验日志的名称保留 Projectile，指战斗对象的事件名。

## 人律首发与连发的冰弓

沿用原有双 UV 骨骼网格、弓弦和拉弓动作。两份轨道在 Catalog 中各覆盖第 0 槽。材质 `M_EG_TidalBow` 以 UV0 读取原彩，以 UV1 读取 `T_EG_TidalField`，避免在世界坐标中投影导致滑动。第二张是线性 BC7 数据纹理，R 表示到轮廓的有符号距离，G 表示局部横向位置，B 表示绑定姿势的纵深。分叉处限制高光宽度。

- 导入源为 `SourceArt/Weapons/Derived/T_EG_TidalField.png`。仅检查或调整着色时，不需要重做纹理。若要核对制作源，运行 `python "$fx/bow_field.py" --check`。它使用项目本地的 SourceArt/Weapons/Derived/icebow-source-attributes.json，也可传 --source 指向保留的同版属性文件。不要用其他版本的 UV 覆盖。
- 用官方 MCP 在当前项目执行 `& "$fx/Build-TidalBow.ps1" -Mode Update` 写入材质。已有数据纹理默认只校验来源与同步属性。显式加 -Rebake 才覆盖该纹理。修改绑定时另执行 `& "$fx/../../Campaign/Sync-Campaign.ps1" -Mode Update -Only "Heroes/DA_Hero_Human"`。另起冷进程运行 Verify。
- 自动化 `GlassBow` 从两个动作出发，取引擎内骨骼网格各三角面的 UV 重心和绑定纹理的原始通道，检查几何场与第二套 UV 的覆盖比例。该检查不衡量远景采样后的曝光。
- `vane.py` 读取 Ocean 五帧起弓、两帧离弦的原图，按固定窗口检测亮区连通块和蓝色轮廓，写入 `BowWindows.json`。右窗同时包含邻近单位。此处统计是屏幕像素计数，不能解释为物理透明度。

## 调整示例

只运行有变更的步骤。先确认实例中没有未保存的同名资产修改，保留工作副本。示例为已存在的炮口与炮弹。

```powershell
$fx = "Scripts/Build/Presentation/CombatFX"
& ./Scripts/UnrealMCP/check_connection.ps1
& "$fx/Build-Materials.ps1" -Mode Update -Only "Prism,Motes"
& "$fx/Build-Systems.ps1" -Mode Update -Only "VillV.MainMuzzle,VillV.Cannon"
& "$fx/../Sync-Cues.ps1" -Mode Update -Only "GameplayCue.Hero.VillV.MainMuzzle,GameplayCue.Hero.VillV.Cannon"
```

若冷启动后出现引脚正确、但模拟仍输出默认方向的单层，在保留原资产后可以给 Update 加上 `-Only "VillV.Cannon" -RefreshAxes @("VillV.Cannon.Slug")`。只对有方向或贴地属性的层使用。它在编辑器内对该层临时切换输入、等待编译，再还原所需的链接或向量并等待编译。校验失败时不保存该系统。处理后重新启动并检查实际粒子输出。

切换模板、渲染器或发射方式时，`-RebuildEmitters` 会在选定系统中重建发射器。先限制 `-Only`。若删除或改名某一层，核实旧包的引用后单独处理。脚本不会批量删除多余的资产。审计会报告孤立的发布包。

## 从冷读到复盘

关闭写入使用的实例。启用 D3D12 和官方 MCP，重新打开本项目。下面使用独立的新证据目录，避免与历次验收混合。

```powershell
$ErrorActionPreference = "Stop"
$fx = "Scripts/Build/Presentation/CombatFX"
$dest = Join-Path $PWD ("Saved/UE59/CombatReview/" + (Get-Date -Format "yyyyMMdd-HHmmss") + "/Pass1")
New-Item -ItemType Directory "$dest/Data" | Out-Null
& ./Scripts/UnrealMCP/check_connection.ps1
& ./Scripts/Build/Campaign/Sync-Campaign.ps1 -Mode Verify *> "$dest/Data/campaign.txt"
& ./Scripts/Build/Presentation/Sync-Cues.ps1 -Mode Verify *> "$dest/Data/cues.txt"
& "$fx/Test-CombatFX.ps1" -Mode Verify -OutputDirectory $dest
```

关闭本次验证的编辑器后，在相同 PowerShell 会话继续。按需将引擎位置传给编译与录制脚本。

```powershell
& ./Scripts/Build/Test-UE59.ps1 -OutputDirectory "$dest/Checks" *> "$dest/checks.txt"
python ./Scripts/Build/release_gate.py $dest
if ($LASTEXITCODE) { throw "Release gate failed" }
& "$fx/Test-CombatFX.ps1" -Mode Capture -OutputDirectory $dest
& "$fx/Test-CombatFX.ps1" -Mode Report -OutputDirectory $dest
```

- `Data/effects.json` 保存包散列。MCP 收据记录编译、层数、变量和蓝图字段。全量校验还会反查未绑定的英雄、Boss、怪物和通用系统。
- `coverage.json` 把启动记录、骨骼、有效投影、原图和接触表关联起来。每条五帧，完整战斗的同一帧可能包含多个并发效果。不能把各条采样数相加当独立帧率。
- `Radii.json` 从未缩放的 1920×1080 图像检测两侧亮边并与棋盘投影比较。`Flame.json` 检查火翼中心、点火暖白区、状态尾段和终审跳字。`Highlights.json` 依次保存固定窗口的发亮、蓝白、高白像素数和发亮跨度。颜色阈值只适用于固定摄像机、场景与输出模式。
- `Layers.json` 记录两类 Sim Cache 读取。Shared 开始之前使用独立的单步系统检查所有层的粒子数、尺寸、年龄和方向，采集完成即销毁。实拍中在各弹道第三次曝光时读取正式组件，不额外推进游戏。两组都验证，每层记录不会计入战斗触发次数。
- `Shafts.json` 保留各帧的连通域面积、长宽比、夹角、中心偏移和沿轨迹投影长度。夹角对称，箭头处在错误的一端仍能有 0° 夹角。Boss 的锥箭用轮廓质心相对于轴向中点的有向偏移来区分正反。
- `Subject.json` 取 Shared、Prism 中前后排各一条实际血条作对比，核对中排红色重击的受击者位置，同时检查判决与雷暴中三名受击敌人的相邻血条以及中央金字面积、横向偏移。取 Forge 电击区域内的敌人身体测暖色、绿色和暗部比例。原图窗口随构图设定，重排机位或场景需重新确认目标位置。
- `Projectiles/index.html` 与 Flight-1 至 Flight-4 展示 16 件道具各五张原尺寸局部图，点击可看完整 1080p 图。可单独运行 `python "$fx/review_flights.py" $dest`。审核曝光文件名及散列后，按每帧实际组件的投影取景，不做抠图和补画。coverage.json 和运行日志还会检查每帧模型身份、切线与中心。Refraction.json 以弹心为中心在 19×19 像素窗口内测量紫晶与红色血条的像素数，查找箭雨遮挡和后排血条相交。
- `Wings.json` 逐帧检查每件宽翼网格的实际旋转是否在各自幅度内。Report 会调用 `review_flights.py --strict-wings`。每条必须有 5 次按序编号的投影，各自的归一化点积不得低于配置角度的余弦值（日志容差 0.0001）。它测的是宽翼几何朝向，无法代替屏幕可读性检查。
- `Vitals.json` 从原图量取四对血条与等级数字，并检查同次破盾、掉血读数的相对位置。`Porcelain.json` 记录远近不同棋格在截图中的亮度差。颜色指标是 sRGB 读数，只用于同机位回归。
- 上级目录的 `index.html` 可切换轮次、局部及完整原图。每个画面仍要肉眼检查武器尖、遮挡、余焰、消散和文字主次。
- Review 使用受控编队、触发与时间膨胀。Shared 中的棋盘及部分怪物启动动作在同一模型上单独发射，伤害、护盾、回复、弹道和区域走正式结算路径。通关、自然帧时和独立包均须另外验证。


## 星海地表与侵蚀屏障

- 人律的 `StarSea` 领域以 `AEGStarSeaField` 为生命周期边界。位置取领域中心，`origin=Board` 取棋盘朝向与半宽。使用 `Contact` 会把施术者转身带给网格。七格每格 500 cm，基准半宽 1,750 cm。持续时间与 `OriginSeconds` 同步为 8 秒，地表只生成一次，星尘继续循环。离场由原有 zone 移除立即停止。
- `StarSea.ush` 只供 `MI_Human_SeaOfStars_FloorStarmap` 使用。内圈棋格与外圈使用连续采样，Cloud、Star、Mask 沿用项目的原贴图。调整单位数或 Cue 缩放后同步校验 Design 的格数、格宽、缩放和原始宽度，核对 `Ocean_Human_StarSea` 五帧和 `Ocean_Human_Manta` 的退场。
- `Veil.ush` 的式样 4 供 `Corruption.Barrier` 和 `Corruption.Break` 共享。前者跟随 `State.Boss.Barrier`，后者由独立碎裂事件驱动。两者使用实际挡板的长宽比例，外观不参与受击、阻挡或破盾判定。复测 `Abyss_Corruption_Barrier` 与 `Abyss_Corruption_Break`。
- 编辑器更新使用 `Build-Materials.ps1 -Mode Update -Only StarSea,Veil`（在 PowerShell 中给逗号分隔的字符串加引号）。按需同步 `Build-Systems.ps1` 的 Human.StarSea 和 `Sync-Cues.ps1` 的 GameplayCue.Hero.Human.StarSea。冷启动后以 Verify 模式重新读取，并运行 `audit.py --full` 与 Shipping 源清单核对。
