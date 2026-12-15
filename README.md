# 往世之弈 · ElyGambit

一款以《崩坏3》往世乐土为背景的非官方单机自走棋。在 7×7 棋盘上招募和部署英桀，调整站位、合成升星、选择刻印与终局路线，挑战七关和侵蚀之律者。

## 版本与资源

| 入口 | 包含内容 |
| --- | --- |
| 当前分支 · UE 5.9 | C++ 模块、棋盘地图、战役数据、控件和动画蓝图、蒙太奇、自动化测试 |
| [重构前的界面源码](https://github.com/uq-games/ElyGambit/tree/03784a5007c499464c62fd76679d1c32deafbc04/Source/ElyGambit/Private/UI/Widget) | UE 5.8 刻印长按、手牌悬浮和商店交互的 C++ 实现 |
| [历史 Windows 发行版](https://github.com/uq-games/ElyGambit/releases/tag/v1.0.0-rc2) | UE 5.8 玩家包和热更新演示，与本分支的界面及操作有差异 |

本分支未附角色原画、模型、原始动画、配音、音乐及影片库。蓝图和地图中保留了这些资源的引用。仅下载本仓库可以阅读实现，运行完整战役还需配套资源。

## 从庭院到终局

主菜单和战役共用一张庭院地图。开始游戏后，镜头从两位棋手身旁转向棋盘。在商店购买角色，拖到己方格子，布阵后开战。棋子会自行寻敌、移动、普攻和施法。每场战斗只结算一次。第二、第四关后选择刻印，第六关后选择终局路线。终局失利时可回到第六关结算后的阵容，重新选路挑战。

## 从源码看一局游戏

| 想了解什么 | 阅读入口 |
| --- | --- |
| 一张卡如何定义角色、技能与成长 | [Core 数据类型](Source/ElyGambitCore/Public/) · [战役配置与表格](Scripts/Build/Campaign/) |
| 谁持有手牌、金币、刻印和关卡进度 | [局内子系统](Source/ElyGambitGameplay/Private/Run/) · [棋盘与寻路](Source/ElyGambitGameplay/Private/Board/) |
| 一次施法如何产生伤害、护盾和状态 | [Gameplay Ability](Source/ElyGambitGameplay/Private/Abilities/) · [属性与结算](Source/ElyGambitGameplay/Private/GAS/) |
| 战斗事件如何驱动动作、特效、音频与演出 | [表现层](Source/ElyGambitPresentation/Private/Presentation/) · [GameplayCue 资产](Content/Blueprints/FX/GameplayCues/) |
| 点击和拖牌如何交给玩法，结果如何回到界面 | [CommonUI 页面栈](Source/ElyGambitUI/Private/Layout/) · [视图模型](Source/ElyGambitUI/Private/ViewModels/) · [控件蓝图](Content/Blueprints/UI/) |
| 如何在两局之间确认并应用签名配置 | [EGLivePatch](Plugins/EGLivePatch/) · [基础版 1.0 契约和校验](Scripts/LivePatch/README.md) |
| 如何复现一局并验证重试与清理 | [玩法契约](Source/ElyGambitGameplay/Private/Tests/) · [七关 PIE](Source/ElyGambitEditor/Private/Tests/EGFullCampaignPIE.cpp) |

构建与测试步骤见[开发说明](Docs/DEVELOPMENT.md)。原作角色、音乐和其他第三方内容归各自权利人所有，详见[来源与许可](Docs/THIRD_PARTY.md)。

作者 [往世的涟漪 / uq-games](https://github.com/uq-games)　·　[问题反馈](https://github.com/uq-games/ElyGambit/issues)
