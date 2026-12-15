# 在 UE 5.9 中构建和验证往世之弈

## 工程依赖

使用 Windows x64、Unreal Engine 5.9、对应的 Visual Studio C++ 工具链及 Windows SDK。项目使用 UE 5.9 头文件包含顺序和独立编译单元。运行模块与已启用的引擎插件见[工程描述](../ElyGambit.uproject)。[KawaiiPhysics](../Plugins/KawaiiPhysics/) 随工程提供，[许可证](../Plugins/KawaiiPhysics/LICENSE) 保留在插件目录。

仓库保存项目源码、配置、测试、战役数据和与实现配套的蓝图。角色模型、完整动画库、材质、音频、视频等内容需要另行取得合法授权并保持原有引用关系。仅克隆源码无法复现完整工程的 PIE 和打包验收。请勿提交本地编辑器偏好、签名私钥、生成目录或外部素材原件。

## 阅读顺序

1. [Core](../Source/ElyGambitCore/) 定义主资产、原生标签、能力授予和跨模块契约。[战役源表](../Scripts/Build/Campaign/) 供编辑器同步与回读校验。游戏从 Asset Manager 发现主资产，运行时无需读取这些源表。
2. [Gameplay](../Source/ElyGambitGameplay/) 持有经济、阵容、奖励、棋盘和战斗。准备与战斗沿用同一棋子实例。查看 [RunDirector](../Source/ElyGambitGameplay/Private/Run/EGRunDirectorSubsystem.cpp) 了解流程切换，再从 [DamageExecution](../Source/ElyGambitGameplay/Private/GAS/EGDamageExecutionCalculation.cpp) 跟到 [AttributeSet](../Source/ElyGambitGameplay/Private/GAS/EGAttributeSet.cpp)。
3. [Presentation](../Source/ElyGambitPresentation/) 观察战斗事件，调度动画图、通知、Niagara、音频和序列。庭院主菜单、半圈开场和战斗共用地图，返回主菜单会重建世界。[UI](../Source/ElyGambitUI/) 与表现层分别依赖玩法和核心模块。
4. [EGLivePatch](../Plugins/EGLivePatch/) 提供 1.0 签名配置。默认离线。只有在主菜单确认成功的修订才参与新局快照。[离线校验和密钥配置](../Scripts/LivePatch/README.md) 可独立于 UE 运行。
5. [Editor](../Source/ElyGambitEditor/Private/Tests/) 用正式世界验证资源、战役、表现和清理。开发自动化不进入 Shipping。

## 本地复现

从完整工程根目录运行 PowerShell。关闭本项目编辑器后运行离线构建和测试。若引擎另装在其他位置，请给两个 PowerShell 脚本传入 `-EngineRoot`。

```powershell
python Scripts/Build/check_architecture.py --final
python Scripts/LivePatch/test_livepatch.py -v
./Scripts/Optimization/Run-Checks.ps1 -Steps Build,Tests -NullRHI -Tests 'ElyGambit.Contract.+ElyGambit.Architecture.+ElyGambit.SevenStage.PrimaryCampaign'
./Scripts/Build/Test-CampaignPIE.ps1 -Seed 110500 -Route Unity
./Scripts/Build/Test-CampaignPIE.ps1 -Seed 110500 -Route OriginFlower
```

静态检查核对依赖方向和已退役入口。无渲染测试覆盖公开契约、授予回收和资产引用。图形 PIE 从正式入口开始，保留实际寻路、攻击、技能、结算和选奖，输出日志、关卡记录和关键帧。用不同路线复核终局演出与变身期间的时钟。打包和实包操作应独立验证。
