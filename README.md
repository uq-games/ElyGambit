# 往世之弈 · ElyGambit

一款以《崩坏3》往世乐土为背景的非官方同人自走棋。招募英桀，在 7×7 棋盘上调整站位，通过合成和刻印选择构筑阵容，挑战七个关卡与侵蚀之律者。

**[下载 Windows 版](https://github.com/uq-games/ElyGambit/releases/download/v1.0.0-rc2/ElyGambit-Win64.zip)**　·　[游戏实况 · B 站](https://www.bilibili.com/video/BV1h4W26yEKQ)　·　[热更新演示 · 30 秒截图剪辑](https://github.com/uq-games/ElyGambit/releases/download/v1.0.0-rc2/ElyGambit-Preview.mp4)　·　[源码导读](Docs/DEVELOPMENT.md)

![往世之弈 3.0 主菜单实机截图](Docs/Media/v3.jpg)

## 开始游玩

下载 [Windows x64 玩家包](https://github.com/uq-games/ElyGambit/releases/tag/v1.0.0-rc2)（约 932 MiB），完整解压后启动 **往世之弈.exe**。无需安装 Unreal Engine 或 Python。初次启动为 1.0，可离线游玩。

在商店买入角色，将手牌拖到己方棋盘，点击单位查看属性与技能。布阵完成后开战，角色自动寻敌、移动并释放技能。按 `Esc` 可取消拖拽、关闭详情或打开菜单。

| 3.0 第一关布阵 | 2.0 卡牌调整 |
| --- | --- |
| ![第一关的阵型、手牌与资源](Docs/Media/board3.jpg) | ![卡牌等级、生命与攻击对比](Docs/Media/cards2.jpg) |

## 体验内容更新

在同一台电脑上解压[可选发布台](https://github.com/uq-games/ElyGambit/releases/download/v1.0.0-rc2/ElyGambit-PublicServer.zip)，运行 **内容发布台.exe**，点击「发布 2.0」。在游戏主菜单确认「立即更新」，下载完成后查看右下角版本号和「更新内容」。进入第一关后再发布 3.0，本局规则保持不变，返回主菜单即可更新。

玩家包随附基础内容。新版本通过本机 HTTP 服务下发配置和透明标题图，复用已安装的模型、动画和技能。实测同一游戏进程从 1.0 更新到 2.0 和 3.0，两次内容下载分别为 **120,096 B** 和 **117,145 B**，另各有 290 B 签名清单。[查看复现步骤、数据和限制](Scripts/HotUpdate/MenuLive/README.md)

## 技术实现

| 方向 | 源码与实测 |
| --- | --- |
| UE 5.8 · C++ / GAS | [战斗组件](Source/ElyGambit/Private/Components/EGCombatComponent.cpp)协调战斗行为，[技能实现](Source/ElyGambit/Private/Skills/)与[能力系统](Source/ElyGambit/Private/AbilitySystem/)处理技能和效果。 |
| 棋盘与局内成长 | [部署交互](Source/ElyGambit/Private/Placement/)、[关卡与回合](Source/ElyGambit/Private/Game/EGDemoGameMode.cpp)、[刻印候选策略](Source/ElyGambit/Private/Game/EGStigmataOfferPolicy.cpp)。 |
| UMG / Slate 与角色表现 | [主菜单](Source/ElyGambit/Private/UI/Widget/EGOpeningWidget.cpp)、[3D 开场](Source/ElyGambit/Private/Presentation/EGOpeningPresentation.cpp)、[战斗表现](Source/ElyGambit/Private/Presentation/)。 |
| Python 与 UE 客户端 | [内容发布与安装](Scripts/HotUpdate/MenuLive/)、[新局配置校验](Source/ElyGambit/Private/Game/EGMenuEdition.cpp)、[安装包分块差分实验](Scripts/HotUpdate/README.md)。 |
| 性能与验证 | [战斗帧耗时](Docs/CombatPerformance20261212.md)、[开场加载](Docs/OpeningPerformance20261212.md)、[自动化测试](Source/ElyGambit/Private/Tests/)。 |

仓库提供源码与技术资料。完整工程依赖未随仓库分发的游戏资产和部分渲染实现，直接游玩请使用 Release。原作角色、音乐及其他第三方内容归各自权利人所有，详见[来源与许可说明](Docs/THIRD_PARTY.md)。

作者 [往世的涟漪 / uq-games](https://github.com/uq-games)　·　[问题反馈](https://github.com/uq-games/ElyGambit/issues)
