# 往世之弈 · ElyGambit

基于 Unreal Engine 5.9 的单机自走棋，《崩坏3》往世乐土非官方同人作品。

## 星海棋局 · 局间热更新演示

在第一局备战时发布「星海棋局」。这局的 6 点初始崩坏能保持不变。返回主菜单确认更新后，庭院换成星海棋盘，下一局从 **8 点** 开始，游戏全程无需重启。

| Python 内容发布台 | UE 5.9 主菜单实机 |
| :---: | :---: |
| ![选取星海棋局，显示本次 HTTP 传输量](Docs/Showcase/11-publisher.png) | ![确认更新后的星海开局界面](Docs/Showcase/12-starfall.png) |

发布「只调补给」可保留星海画面并调回 6 点。客户端按图片摘要复用缓存，本机 PIE 实测该次 PNG 请求为 **0 次**。发布「重返庭院」可恢复原来的 3D 菜单。

[演示步骤与验证记录](Scripts/LivePatch/README.md) · [签名清单与缓存](Plugins/EGLivePatch/Source/EGLivePatch/Private/) · [游戏内回归测试](Source/ElyGambitEditor/Private/Tests/EGTitlePatchPIE.cpp)

本分支可单独运行发布台。联动演示需要用本分支的完整工程编译客户端，启动时加 `-EGTitlePreview`。下方历史试玩版不含这项演示。

## 原版试玩下载

**Windows 试玩版 · 711.52 MiB**　·　[版本说明与校验](https://github.com/uq-games/ElyGambit/releases/tag/v1.0.0-ue59-final)　·　[实机图集](Docs/Showcase/README.md)

**[百度网盘下载](https://pan.baidu.com/s/19d8ZcpJkX-KEdlIiVwzMOQ?pwd=87vz)**（提取码 `87vz`）　·　[GitHub 直接下载](https://github.com/uq-games/ElyGambit/releases/download/v1.0.0-ue59-final/ElyGambit-1.0.0-ue59-final-Win64.zip)

完整解压 ZIP，双击最外层的 `ElyGambit.exe` 即可离线游玩，无需安装虚幻引擎。

| 商店招募 | 人之律者 · 星海棋盘 |
| :---: | :---: |
| ![备战时在商店挑选英桀](Docs/Showcase/02-draft.png) | ![变身后星海铺满 7×7 棋盘](Docs/Showcase/03-starsea.png) |

在 7×7 棋盘上部署英桀，合成同名棋子，开战后由队伍自动战斗。第二、四关后选择刻印，第六关后从三条路线中选一条挑战侵蚀之律者。终局失利可以回到选路前，换一套打法再战。

想体验星海棋盘，选「光辉矢愿」，再把人之律者从手牌拖上棋盘。

## 工程一览

C++ 将战役、战斗表现和界面分开。GAS 负责技能与伤害结算，GameplayCue 驱动动作和 Niagara 特效，CommonUI 与 MVVM 显示商店、棋盘和战报。

上方两个下载入口都对应 `v1.0.0-ue59-final`。试玩版发布后，`main` 重构了商店合成、棋盘移动、技能取消和界面切换逻辑。此分支在该版本基础上增加了开局画面与补给更新。

<details>
<summary>五个模块的依赖与各版本测试结果</summary>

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
```

| 版本 | 检查项 | 本机结果 |
| --- | --- | --- |
| [重构后源码](Docs/DEVELOPMENT.md#回归测试) | UE 无渲染自动化 | 170 / 170 通过，含 17 个新增用例 |
| 重构后源码 | 编辑器实战 | 七关通关，部分帧耗时与结算时序超标 |
| Windows 试玩版 | UE 自动化 | 153 / 153 通过 |
| Windows 试玩版 | Win64 Shipping | Cook 零错误，2,086 个必需包全部通过校验 |
| Windows 试玩版 | 七场战斗 | 平均 59.99 FPS，P99 帧间隔 18.043 ms |

战斗数据来自 RTX 4050 Laptop、D3D12、1080p 窗口下的一次独立版通关，按游戏线程帧间隔统计。

</details>

[源码与构建](Docs/DEVELOPMENT.md)　·　[战役数据](Scripts/Build/Campaign/)　·　[签名配置更新](Scripts/LivePatch/)　·　[测试与打包](Scripts/Release/)

仓库包含项目源码、蓝图和部分资源。完整运行还需配套模型、动画、音频及影片，试玩请下载上方 ZIP。原作及第三方素材归各自权利人所有，详见[来源与许可](Docs/THIRD_PARTY.md)。
