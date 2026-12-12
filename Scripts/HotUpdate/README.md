# 往世之弈 · 更新工具与验证

[游戏内内容更新](MenuLive/README.md)用于在不结束游戏进程的情况下更新菜单、卡牌和首关配置。本页介绍另一条路径，针对**关闭游戏后的 Windows 安装目录**做增量升级。两者可以独立测试。

## 安装依赖与测试

在 Windows x64 上，从仓库根目录运行以下 PowerShell 命令。使用 Python 3.10，无需下载游戏或安装 UE。

```powershell
py -3.10 -m venv .venv
$py = "$PWD/.venv/Scripts/python.exe"
& $py -m pip install -r Scripts/HotUpdate/requirements.txt
& $py Scripts/HotUpdate/MenuLive/test_editions.py
& $py Scripts/HotUpdate/test_update.py
```

8 项内容更新测试覆盖用户确认、重启恢复、回退、错误签名、损坏、暂停续传和公开发布端。7 项安装目录测试覆盖分块更新、校验修复、回滚、传输中断、路径、文件占用和磁盘空间等。

## 使用两份 Release 复测

将 [rc1](https://github.com/uq-games/ElyGambit/releases/tag/v1.0.0-rc1) 和 [rc2](https://github.com/uq-games/ElyGambit/releases/tag/v1.0.0-rc2) 玩家包分别完整解压到 `rc1`、`rc2` 文件夹。两个输入路径应各自直接包含 `RELEASE-METADATA.json` 和 `SHA256SUMS.txt`。用 Windows 解压时请保留中文文件名。

```powershell
& $py Scripts/HotUpdate/verify_install.py --local-pair ./rc1/ElyGambit ./rc2/往世之弈/Game ./Saved/UpdateCheck
```

[复测程序](verify_install.py)读取两份安装目录，创建临时密钥、发布目录和本机 HTTP 服务，在临时副本中完成升级、校验、重复检查、回滚、中断和续传。输入文件保持不变，输出在 `Saved/UpdateCheck/http.json`。请为临时文件预留至少 5 GiB 空间。

## 本机实测

| rc1 → rc2 · Win64 Shipping | 字节 |
| --- | ---: |
| rc2 ZIP 中 Game 目录各文件压缩大小之和 | 967,305,991 |
| 签名清单 | 1,588,860 |
| 新增块压缩数据 | 108,210,446 |
| 首次更新合计 | 109,799,306 |
| 再次检查的补丁数据 | 0 |

相对同一组文件的 ZIP 压缩体积，首次更新传输量减少 **88.65%**，计算式为 `1 − 109799306 / 967305991`。对照值可用 Python 的 `zipfile.ZipFile.infolist()` 累加路径含 `/Game/` 的 `compress_size`。两边均不计外层启动器、HTTP 头和容器目录开销。重复检查仍需获取清单。此次重建后校验 47 个文件，回滚后再次校验旧版。[实测记录](measurements.json)

结果只适用于这两份构建。重新 Cook、加密或改变压缩布局都会影响复用率。本实验不会给旧包自动安装新的 Python 内容启动器，体验运行时更新请直接使用 rc2 玩家包。

## 从代码看一次升级

- [分块与路径校验](format_eg.py)使用内存映射读取文件，在 16–256 KiB 范围内寻找字节锚点，匹配 SHA-256 相同的旧块。[策略对照](benchmark.py)也可测整包、逐文件和固定分块。
- [发布器](publish.py)生成签名清单和 Zstandard 压缩块。[安装器](updater.py)按需请求缺失块，在独立目录重建，核验文件后再切换活动目录。保留上个版本用于回滚。
- [启动器界面](launcher.py)与[本地发布工具](console.py)用于安装目录实验。Release 中的「内容发布台」使用独立的[内容协议](MenuLive/distribution.py)，两种格式不能混用。
