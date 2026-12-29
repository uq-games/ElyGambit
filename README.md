# 往世之弈 · ElyGambit

基于 Unreal Engine 5.9 的单机自走棋，《崩坏3》往世乐土非官方同人作品。

## 下载与当前分支

**Windows 试玩版 · 711.52 MiB**（对应 `v1.0.0-ue59-final`）　·　[版本说明与校验](https://github.com/uq-games/ElyGambit/releases/tag/v1.0.0-ue59-final)　·　[实机图集](Docs/Showcase/README.md)

**[百度网盘下载](https://pan.baidu.com/s/19d8ZcpJkX-KEdlIiVwzMOQ?pwd=87vz)**（提取码 `87vz`）　·　[GitHub 直接下载](https://github.com/uq-games/ElyGambit/releases/download/v1.0.0-ue59-final/ElyGambit-1.0.0-ue59-final-Win64.zip)

完整解压 ZIP，双击最外层的 `ElyGambit.exe` 即可离线游玩，无需安装虚幻引擎。

| 分支 / 标签 | 状态 | 说明 |
| --- | --- | --- |
| [`v1.0.0-ue59-final`](https://github.com/uq-games/ElyGambit/releases/tag/v1.0.0-ue59-final) | 公开试玩包 | 上方两个下载入口均对应此版本；打包前完成 153 项自动化与七关独立版实测 |
| [`main`](https://github.com/uq-games/ElyGambit/tree/main) | 重构后源码 | 试玩版之后重构了商店合成、棋盘移动、技能取消、UI 生命周期与预加载，不含图片热更新演示 |
| [`codex/ue59-starfall`](https://github.com/uq-games/ElyGambit/tree/codex/ue59-starfall) | 热更新演示 | 2026-12-24 在 `main` 上新增「星海棋局」局间热更新与 Python 内容发布台 |

## 玩法与实机

| 商店招募 | 人之律者 · 星海棋盘 |
| :---: | :---: |
| ![备战时在商店挑选英桀](Docs/Showcase/02-draft.png) | ![变身后星海铺满 7×7 棋盘](Docs/Showcase/03-starsea.png) |

在 7×7 棋盘上部署英桀，合成同名棋子，开战后由队伍自动战斗。第二、四关后选择刻印，第六关后从三条路线中选一条挑战侵蚀之律者。终局失利可以回到选路前，换一套打法再战。

想体验星海棋盘，选「光辉矢愿」，再把人之律者从手牌拖上棋盘。

## 星海棋局 · 局间热更新演示

> 该功能位于独立分支 [`codex/ue59-starfall`](https://github.com/uq-games/ElyGambit/tree/codex/ue59-starfall)（提交 `b7712de`），**未合入 `main` 和上方 `v1.0.0-ue59-final` 试玩包**。

在第一局备战时发布「星海棋局」。这局的 6 点初始崩坏能保持不变。返回主菜单确认更新后，庭院换成星海棋盘，下一局从 **8 点** 开始，游戏全程无需重启。

| Python 内容发布台 | UE 5.9 主菜单实机 |
| :---: | :---: |
| ![选取星海棋局，显示本次 HTTP 传输量](https://raw.githubusercontent.com/uq-games/ElyGambit/codex/ue59-starfall/Docs/Showcase/11-publisher.png) | ![确认更新后的星海开局界面](https://raw.githubusercontent.com/uq-games/ElyGambit/codex/ue59-starfall/Docs/Showcase/12-starfall.png) |

- 发布「只调补给」可保留星海画面并调回 6 点；客户端按 PNG SHA-256 复用本地缓存，实测该次图片请求为 **0 次**（首次正常下载正文 `2,428,815` 字节）。
- 发布「重返庭院」以更高修订号恢复原来的 3D 庭院；断网重启后，已确认的星海画面与 8 点规则会一起恢复。
- 演示使用独立 `-EGTitlePreview` 通道、单独的 Preview 公钥与 `Saved/LivePatch/Preview` 缓存，损坏图片会被拒绝。发布台仅监听本机 `127.0.0.1:18759`，只分发离线预签修订，不含私钥。

[演示步骤与验证记录](https://github.com/uq-games/ElyGambit/blob/codex/ue59-starfall/Scripts/LivePatch/README.md) · [签名清单与缓存](https://github.com/uq-games/ElyGambit/tree/codex/ue59-starfall/Plugins/EGLivePatch/Source/EGLivePatch/Private) · [游戏内回归测试](https://github.com/uq-games/ElyGambit/blob/codex/ue59-starfall/Source/ElyGambitEditor/Private/Tests/EGTitlePatchPIE.cpp)

## 工程一览

C++ 将数据契约、玩法状态、战斗表现和界面拆为五个单向依赖模块，另加独立的 `EGLivePatch` 插件。`UI` 与 `Presentation` 之间零编译依赖，通过 `Core` 中的纯接口与各自子系统通信。

| 模块 / 系统 | 主要实现 | 代码入口 |
| --- | --- | --- |
| 战役与数据 | 主资产目录含 21 份单位定义、12 张卡、42 份能力集、17 枚普通刻印与 3 条终局路线，支持第 6 关检查点重试 | [Core](Source/ElyGambitCore/Public/) · [战役源表](Scripts/Build/Campaign/) |
| 局内流程与经济 | 导演、经济、刻印、资源子系统按 `UWorld` 隔离；交易预览与执行共用规划，用修订号防重复提交 | [Run 子系统](Source/ElyGambitGameplay/Private/Run/) |
| 战斗与技能 | GAS 结算伤害、护盾与状态，提交或扣费回调中取消时退还法力；141 项 GameplayCue 驱动动作与 Niagara 特效 | [GAS](Source/ElyGambitGameplay/Private/GAS/) · [Presentation](Source/ElyGambitPresentation/Private/Presentation/) |
| 棋盘寻路与避让 | 7×7 网格 8 方向 A\* + 格位预约 + 2D ORCA 局部避让，棋盘边界与分隔墙作为静态约束 | [Board](Source/ElyGambitGameplay/Private/Board/) · [ORCA](Source/ElyGambitGameplay/Private/Actor/EGBoardORCA.cpp) |
| 界面与交互 | CommonUI 四层栈 + MVVM、25 份控件蓝图、按世界注册与清理视图模型、拖牌直购、3D 血条与批量飘字 | [UI 布局](Source/ElyGambitUI/Private/Layout/) · [Screens](Source/ElyGambitUI/Private/Screens/) |
| 热更新与门禁 | `EGLivePatch` 离线签发 Ed25519 + CNG SHA-256 1.0 配置；`check_architecture.py` 执行 27 项静态检查 | [EGLivePatch](Plugins/EGLivePatch/) · [架构检查](Scripts/Build/check_architecture.py) |

<details>
<summary>模块依赖与各版本验证结果</summary>

```mermaid
flowchart LR
    Editor --> UI
    Editor --> Presentation
    Editor --> Gameplay
    Editor --> Core
    UI --> Gameplay
    Presentation --> Gameplay
    UI --> Core
    Presentation --> Core
    Gameplay --> Core
    EGLivePatch --> Core
```

| 版本 | 检查项 | 本机结果 |
| --- | --- | --- |
| [`codex/ue59-starfall`](https://github.com/uq-games/ElyGambit/tree/codex/ue59-starfall) | 架构检查 / 无渲染自动化 | 27 项架构检查无违规，170 / 170 通过 |
| `codex/ue59-starfall` | 图形 PIE（热更新） / Shipping | 局中隔离、损坏图拒绝、缓存复用与离线重启均通过；Cook 零错误、2,086 个必需包通过（未复验七关全流程） |
| [重构后源码 `main`](Docs/DEVELOPMENT.md#回归测试) | UE 无渲染自动化 | 170 / 170 通过，含 17 个新增用例 |
| 重构后源码 `main` | 编辑器实战 | 七关通关，部分帧耗时与结算时序超标 |
| Windows 试玩版 `v1.0.0-ue59-final` | UE 自动化 | 153 / 153 通过 |
| Windows 试玩版 `v1.0.0-ue59-final` | Win64 Shipping | Cook 零错误，2,086 个必需包全部通过校验 |
| Windows 试玩版 `v1.0.0-ue59-final` | 七场战斗 | 平均 59.99 FPS，P99 帧间隔 18.043 ms |

战斗数据来自 RTX 4050 Laptop、D3D12、1080p 窗口下的一次独立版通关，按游戏线程帧间隔统计。

</details>

[源码与构建](Docs/DEVELOPMENT.md)　·　[战役数据](Scripts/Build/Campaign/)　·　[签名配置更新](Scripts/LivePatch/)　·　[测试与打包](Scripts/Release/)　·　[UE 5.8 历史版 `v1.0.0-rc2`](https://github.com/uq-games/ElyGambit/releases/tag/v1.0.0-rc2)

仓库包含项目源码、蓝图和部分资源。完整运行还需配套模型、动画、音频及影片，试玩请下载上方 ZIP。原作及第三方素材归各自权利人所有，详见[来源与许可](Docs/THIRD_PARTY.md)。
