# 在运行中的游戏里更新内容

**[下载 Windows 玩家包和可选发布台](https://github.com/uq-games/ElyGambit/releases/tag/v1.0.0-rc2)**　·　[约 30 秒的实机截图剪辑](https://github.com/uq-games/ElyGambit/releases/download/v1.0.0-rc2/ElyGambit-Preview.mp4)

`1.0.0-rc2` 是 Windows 客户端构建号。菜单里的 1.0、2.0、3.0 是内容版本，均运行在这个客户端上。游戏只附带 1.0 的配置。发布台是独立进程，放在另一个文件夹即可。

## 从 1.0 开始

1. 完整解压两个 ZIP，在同一台电脑运行「往世之弈.exe」和「内容发布台.exe」。直接启动内层 Game 的程序会跳过更新服务。
2. 在发布台点「发布 2.0」。主菜单提示更新，确认后才下载，可以暂停和续传。完成后显示单人开场和新标题图。点「更新内容」可查看卡牌的等级、生命和攻击变化。
3. 开始对局，记下第一关的资源和敌方站位。此时发布 3.0，已开始的对局不会改变。返回主菜单确认更新，再开新局对照下表。
4. 退出发布台后重启游戏，检查上次安装的内容是否保留。再次运行发布台，发布 1.0 并在游戏确认即可回退。

| 下载中 | 完成后 |
| --- | --- |
| ![1.0 收到更新](../../../Docs/Media/download2.jpg) | ![2.0 单人开场](../../../Docs/Media/v2.jpg) |

| 内容 | 开场 | 初始资源 | 手牌数 | 第一关敌人数 | 首次获取的内容大小 |
| --- | --- | ---: | ---: | ---: | ---: |
| 1.0 | 双人 | 6 | 2 | 3 | 随玩家包提供 |
| 2.0 | 侵蚀之律者 | 10 | 3 | 4 | 120,096 B |
| 3.0 | 爱莉希雅 | 14 | 4 | 5 | 117,145 B |

实测 Windows Shipping 客户端在同一进程内完成两次更新。大小是配置头、分隔符与 PNG 的合计，每版另有 290 B 签名清单，未计 HTTP 头。复用缓存时实际下载可能更少。发布台默认限速 32 KiB/s，便于观察暂停与续传。

## 一次更新如何生效

1. [发布台](release_server.py)在 `127.0.0.1:18763` 提供只读 HTTP。私有发布端用 Ed25519 签名。公开版只可选用导出时已签名的清单，核对公钥、版本号、文件大小和摘要后原子替换当前频道。
2. [Python 启动器](editions.py)通过 ETag 检查清单，用内置公钥[验证签名和产品标识](distribution.py)。确认后按 SHA-256 下载对象，部分文件用 HTTP Range 续传。校验完成后先暂存。
3. [UE 主菜单](../../../Source/ElyGambit/Private/UI/Widget/EGMenuLiveWidget.cpp)通过本机临时端口和会话令牌获取候选内容。UE 校验配置与图片后回执，启动器再提交安装指针。拒绝候选内容时保留原版本。
4. [新局初始化](../../../Source/ElyGambit/Private/Game/EGMenuEdition.cpp)从已有卡池和关卡定义解析配置，校验后启动。角色、技能、3D 模型和动画均来自客户端。这里没有在线替换 C++、加载远程代码或更新 IoStore 容器。

这是本机发布环境，允许人为回退到已签名的旧内容。未实现公网分发、账号权限、密钥轮换或强制防降级。安装记录位于 `%LOCALAPPDATA%\ElyGambit\ContentUpdates`，按游戏路径区分。复测时可对照其中的 `install.log`。

## 运行测试与构建

从仓库根目录执行[依赖安装与测试](../README.md)。测试使用临时密钥和真实回环 HTTP，无需 UE。需要自行构建启动器时，使用 Windows、Python 3.10 x64（含 Tk）和 PowerShell 7。

```powershell
$dest = Join-Path $env:TEMP ("ElyGambit-" + [guid]::NewGuid())
./Scripts/HotUpdate/MenuLive/Build.ps1 -Destination $dest -Python "$PWD/.venv/Scripts/python.exe"
```

将 Release 玩家包中的整个 `Game` 目录放入输出的 `Player`。用新生成的 `Player` 和 `PublicServer` 配对测试。每次新建目录会生成不同密钥，不能混用两套发布台。构建直接使用 [editions](editions/) 中的 PNG，无需重新渲染字体。

**仅分发 Player 和 PublicServer**。保留私有 `Publisher` 目录及其 `signing.key`，不要上传。需要自行修改内容时，在私有目录调整 JSON 和 PNG，再运行该目录下的发布台签发。
