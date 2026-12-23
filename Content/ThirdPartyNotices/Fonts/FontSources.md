# 往世之弈 · 字体来源与许可

界面字体以 Unreal FontFace 和 Runtime Font 资源嵌入游戏。下列 9 个上游文件对应 8 份 SIL Open Font License 1.1 文本。原作者、版权与保留字体名声明以本目录随附的各份原文为准。`F_EG_` 和 `FF_EG_` 是工程内的资产名前缀。

## 战斗数字 · Barlow Condensed ExtraBold Italic

Copyright 2017 The Barlow Project Authors (https://github.com/jpt/barlow). SIL Open Font License 1.1, see [OFL-BarlowCondensed.txt](OFL-BarlowCondensed.txt).

[Upstream font file](https://github.com/google/fonts/blob/main/ofl/barlowcondensed/BarlowCondensed-ExtraBoldItalic.ttf) retrieved 2026-12-19. Unmodified TTF SHA-256 331783DAE9EC0C398F4D32C9FD5A56D4C602CAA0C1628C2B9CBFE93F48EB68C9. Imported as FF_EG_BarlowImpact. F_EG_BarlowImpact uses the existing Resource Han Rounded Medium face for CJK fallback.

## 棋盘与菜单

|资源|用途|上游文件与版本|源文件 SHA-256|许可|
|---|---|---|---|---|
|F_EG_WenKaiScreen|标题、名字、对白|[LXGWWenKaiGBScreen.ttf](https://github.com/lxgw/LxgwWenKai-Screen/releases/download/v1.530/LXGWWenKaiGBScreen.ttf) Version 1.530, October 19,2026|0df4009ac9dce6eb3b8cb4c4e90de67bb9745e8992a255c03a58dd5fe3f1e503|[LXGWWenKaiGBScreen](OFL-LXGWWenKaiGBScreen.txt)|
|F_EG_Rounded|说明、技能正文|[ResourceHanRoundedCN-Regular.ttf](https://github.com/CyanoHao/Resource-Han-Rounded/releases/download/v0.990/RHR-CN-0.990.7z) 0.990|1c5c623f008eabef10c45135a48b01b46311f9369c28857355872cfe05f48dc0|[ResourceHanRounded](OFL-ResourceHanRounded.txt)|
|F_EG_RoundedMedium|按钮、标签、强调|[ResourceHanRoundedCN-Medium.ttf](https://github.com/CyanoHao/Resource-Han-Rounded/releases/download/v0.990/RHR-CN-0.990.7z) 0.990|b2ec1727fbc04b70255db6cb71be0eca3b7a7167ef11655059c5576cc920143f|[ResourceHanRounded](OFL-ResourceHanRounded.txt)|
|F_EG_Spectral|等级、计时与数值|[Spectral-SemiBold.ttf](https://raw.githubusercontent.com/google/fonts/e4acad48be939e92f6fa35a006453db71be1f868/ofl/spectral/Spectral-SemiBold.ttf) Version 2.005, ttfautohint (v1.8.4.7-5d5b)|5f86915a744832ecf6e4a17ab04bea091b9fa992ef5164ff65ae34c1da2fe94b|[Spectral](OFL-Spectral.txt)|

## 界面字库导入记录

下表按初次导入时的用途列示。Cinzel 使用静态 Regular 字重，中文由 CJK 字库提供。工程内保留 `SourceArt/UI/Fonts20261106`、`Fonts20261216` 和 `Fonts20261219` 三组源文件。早期四套字体的导入记录和字形覆盖样本在第一组的 `README.md` 与 `font_inspection.json` 中。

| 角色 | 文件 | 字体内部版本 | 来源（固定 URL） | SHA-256 |
|---|---|---|---|---|
| Body 正文 | `NotoSansSC-Regular.otf` | Version 2.002（`2.002;GOOG;NotoSansSC-Regular;ADOBE`） | google/fonts 静态字体快照 commit `beff1d8226e598dfaf06f9f8312c01021f70e9d2`（2021-07-29，变量字体迁移之前的静态 OTF）<br>https://raw.githubusercontent.com/google/fonts/beff1d8226e598dfaf06f9f8312c01021f70e9d2/ofl/notosanssc/NotoSansSC-Regular.otf | `04da2dac7dc3960fad1046d75b9a61ee30ecf3de8dd3b71a7860fbb99492ac21` |
| Heading 标题 | `NotoSerifCJKsc-Regular.otf` | Version 2.003（`2.003;GOOG;NotoSerifCJKsc-Regular;ADOBE`） | 复用 `SourceArt/UI/StigmataSelectionC20261105/Fonts/NotoSerifCJKsc-Regular.otf`（2026-11-05 圣痕界面导入所用同一字节拷贝，原文件未改动），上游 https://github.com/notofonts/noto-cjk | `2a2eae2628df83556c54018c41e20fa532c1b862c5256ae8b3f23feb918d12ca` |
| Narrative 叙事 | `LXGWWenKai-Regular.ttf` | Version 1.530（2026-10-18） | lxgw/LxgwWenKai Release `v1.530`<br>https://github.com/lxgw/LxgwWenKai/releases/download/v1.530/LXGWWenKai-Regular.ttf | `2d73eea94ad808999d90c0000c239a84a33b09d4bc6ab6c5b8bbf1eda8a7fc8b` |
| Numerals 数字 | `Cinzel-Regular.ttf` | Version 2.000（静态 Regular） | google/fonts commit `45071f07c63e863a539442ef3562b71ab1f147a6`（2020-07-22，“cinzel: v2.000 added”），静态目录 `ofl/cinzel/static/`，上游 https://github.com/NDISCOVER/Cinzel<br>https://raw.githubusercontent.com/google/fonts/45071f07c63e863a539442ef3562b71ab1f147a6/ofl/cinzel/static/Cinzel-Regular.ttf | `af0031129f27dc752e8629a80b793d27abea94027faa27cc660c3fc33f607a1f` |

## 随附许可原文

Noto Sans SC 与 Cinzel 使用上表各自 Google Fonts 提交中的许可。Noto Serif CJK SC 对应 noto-cjk 的 `f8d157532fbfaeda587e826d4cd5b21a49186f7c` 提交中的 `Serif/LICENSE`。LXGW WenKai 的 `OFL.txt` 来自 v1.530，声明保留字体名「霞鹜」「霞鶩」「落霞孤鹜」「落霞孤鶩」和「LXGW」。

| 文件 | SHA-256 |
|---|---|
| [OFL-BarlowCondensed.txt](OFL-BarlowCondensed.txt) | `186d750eb496a4c17a76385f82be6aea2ac1cf2de074a811d63786cf374ea73f` |
| [OFL-Cinzel.txt](OFL-Cinzel.txt) | `f2b3029aba64c378bf0963b62945eee15e564fe4330b934c8f2eb058282b5e83` |
| [OFL-LXGWWenKai.txt](OFL-LXGWWenKai.txt) | `1a25e35da1031c6c3436fde545bb9cb5aca954e9873afe510c834b8b79bd21a0` |
| [OFL-LXGWWenKaiGBScreen.txt](OFL-LXGWWenKaiGBScreen.txt) | `a4ff8a4963b8df01f2d5c2b94a9ad34d883ab704888bc35b7125ef9d3edd4385` |
| [OFL-NotoSansSC.txt](OFL-NotoSansSC.txt) | `5e0da210fb04058a8c0087985d2d456b931c2579811a49655721d3cf0c36b6d6` |
| [OFL-NotoSerifCJK.txt](OFL-NotoSerifCJK.txt) | `6a73f9541c2de74158c0e7cf6b0a58ef774f5a780bf191f2d7ec9cc53efe2bf2` |
| [OFL-ResourceHanRounded.txt](OFL-ResourceHanRounded.txt) | `7abe5f490780cd2fd5a67502b993e244ef87d631fb7b98244e9819ff590da4af` |
| [OFL-Spectral.txt](OFL-Spectral.txt) | `904cdad0f1cb2ed37d0e744e8b4cdc43cb2de8dd31f7db70ecc93042fffcaf64` |
