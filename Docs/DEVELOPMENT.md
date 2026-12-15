# 在 UE 5.9 中构建和验证往世之弈

## 工程依赖

使用 Windows x64、Unreal Engine 5.9、对应的 Visual Studio C++ 工具链及 Windows SDK。项目使用 UE 5.9 头文件包含顺序和独立编译单元。运行模块与已启用的引擎插件见[工程描述](../ElyGambit.uproject)。[KawaiiPhysics](../Plugins/KawaiiPhysics/) 随工程提供，[许可证](../Plugins/KawaiiPhysics/LICENSE) 保留在插件目录。

仓库保存项目源码、配置、测试、战役数据和与实现配套的蓝图。角色模型、完整动画库、材质、音频、视频等内容需要另行取得合法授权并保持原有引用关系。仅克隆源码无法复现完整工程的 PIE 和打包验收。请勿提交本地编辑器偏好、签名私钥、生成目录或外部素材原件。

## 阅读顺序

1. [Core](../Source/ElyGambitCore/) 定义主资产、原生标签、能力授予和跨模块契约。[战役源表](../Scripts/Build/Campaign/) 供编辑器同步与回读校验。游戏从 Asset Manager 发现主资产，运行时无需读取这些源表。
2. [Gameplay](../Source/ElyGambitGameplay/) 持有经济、阵容、奖励、棋盘和战斗。准备与战斗沿用同一棋子实例。查看 [RunDirector](../Source/ElyGambitGameplay/Private/Run/EGRunDirectorSubsystem.cpp) 了解流程切换，再从 [DamageExecution](../Source/ElyGambitGameplay/Private/GAS/EGDamageExecutionCalculation.cpp) 跟到 [AttributeSet](../Source/ElyGambitGameplay/Private/GAS/EGAttributeSet.cpp)。
3. [Presentation](../Source/ElyGambitPresentation/) 观察战斗事件，调度动画图、通知、Niagara、音频和序列。庭院主菜单、半圈开场和战斗共用 `L_ElysianBoard_7x7`。返回主菜单会重建世界。
4. [UI](../Source/ElyGambitUI/) 与 Presentation 各自依赖 Gameplay 和 Core。通过 [Core 场景服务](../Source/ElyGambitCore/Public/EGSceneServices.h) 发起开场、查询演出和访问音频。[根布局](../Content/Blueprints/UI/Root/) 分别管理常驻界面、抽屉、模态框和叠加层。[视图模型子系统](../Source/ElyGambitUI/Private/Layout/EGViewModelSubsystem.cpp) 在世界开始时安装模型，离开时解绑委托并从 GameInstance 的 MVVM 集合移除。交易使用版本号防止重复提交，控件列表在输入派发结束后刷新。
5. [EGLivePatch](../Plugins/EGLivePatch/) 提供 1.0 签名配置。默认离线。只有在主菜单确认成功的修订才参与新局快照。[离线校验和密钥配置](../Scripts/LivePatch/README.md) 可独立于 UE 运行。
6. [Editor](../Source/ElyGambitEditor/Private/Tests/) 用正式世界验证资源、战役、表现和清理。开发自动化不进入 Shipping。

## 修改界面

打开 [UI 目录](../Content/Blueprints/UI/) 下对应的 WBP，在 Designer 修改布局，在 Styles 调整 CommonUI 样式。保留基类要求的控件名称和类型。需要新数据时，在对应视图模型上声明 FieldNotify 属性并建立 MVVM 绑定。手牌、商店、刻印、血条和飘字复用带条目类的 Dynamic Entry Box。新增页面类须同时更新正式游戏配置和[同步数据](../Scripts/Build/Campaign/DA_GameConfig_Default.json)。

PIE 中 Escape 先交给 CommonUI 返回操作。要结束 PIE，可使用编辑器工具栏的停止按钮。棋盘输入依赖 Enhanced Input，弹窗激活时会阻止部署操作。

## 本地复现

在完整工程根目录使用 PowerShell 7。关闭本项目编辑器，再运行下列命令。脚本接受 `-EngineRoot` 和新的 `-OutputDirectory`。Python 需要安装 LivePatch 校验脚本使用的依赖。

```powershell
./Scripts/Build/Test-UE59.ps1 -DataValidation -PIE
```

脚本先执行 `python Scripts/Build/check_architecture.py --final` 和签名校验，分别以非统一编译构建 Editor、Game 的 Win64 Development 目标，再跑无渲染公开契约。预期的刻印和动作测试从正式目录推导。缺失测试、未完成项和失败项都会中止流程。`-DataValidation` 额外调用引擎资产校验。`-PIE` 在 DX12 下依次启动四轮独立的图形验证。

| Scenario | 从界面操作到结果的检查 |
| --- | --- |
| Title | 原版双人庭院标题，设置、基础更新窗口、Escape 返回、开始，沿运镜采集 11 个视点并检查中段半径和最终交接 |
| Board | 拖牌、取消、手牌换位、出售、商店购买、部署、检视、统计和暂停 |
| Natural | 用同一随机种子买牌、合成、部署、选刻印，逐关记录实际战斗结果，检查终局、重开和返回标题 |
| Retry | 先选「因你而在的故事」，在检视面板出售可售棋子，战败后点重试。对比第六关阵容、资源、刻印、侵蚀度和结算记录，再选「光辉矢愿」战斗 |

需要单独复现时，使用已编译的编辑器运行相应场景。图形测试保留实际战斗和影片播放，逐次核对界面与玩法版本。一轮战役的通过条件包括七关结算和终局胜利，允许中间关卡失利。

```powershell
./Scripts/Build/Test-CampaignPIE.ps1 -Scenario Natural -Seed 110500 -Route Unity
./Scripts/Build/Test-CampaignPIE.ps1 -Scenario Retry -Seed 110500 -Route OriginFlower
```

结果默认位于 `Saved/UE59`。查看各轮的 `Automation/index.json`、`outcome.json`、日志与截图。图形 PIE 只验证当前工程的编辑器运行路径。
