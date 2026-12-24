# 星海棋局 · 局间热更新

在 Windows 上使用 Python 3.10 或更新版本并安装 Tk。以下命令从工程根目录执行。发布台可独立预览三个版本，联动需使用此分支编译的 UE 5.9 客户端。

```powershell
python -m pip install -r Scripts/LivePatch/requirements.txt
python Scripts/LivePatch/publisher.py
```

1. 打开内容发布台，保持窗口运行。启动本分支的游戏并附加 `-EGTitlePreview`，例如 `.\Play\ElyGambit.exe -EGTitlePreview -windowed`。如果发布台 EXE 和 `Play` 文件夹并排，也可直接点「启动演示客户端」。
2. 新演示配置从双人庭院和 6 点开局。开始第一局后，在发布台选「星海棋局」并点击「发布所选内容」。本局余额不变。回主菜单确认，关闭更新面板，星海棋盘取代庭院背景，下一局初始崩坏能为 8。
3. 选「只调补给」并发布。客户端已缓存相同的 PNG 时只读取新清单，图片传输为 0 字节。返回主菜单确认后依旧显示星海，下一局改回 6 点。
4. 发布「重返庭院」并确认，恢复原菜单和 6 点开局。恢复使用更高修订号。下次演示可再次发布「星海棋局」。

![内容发布台](../../Docs/Showcase/11-publisher.png)

### 发布和验证

发布台只监听本机 `127.0.0.1:18759`，每次选择一份离线签发的清单供客户端下载。统计的是本次发布后服务端写出的图片正文，不包含清单或 HTTP 头。发布台记录已发布修订，客户端记录已确认修订，二者可以不同。演示只在显式启动参数下使用独立的 Preview 公钥、每 3 秒轮询及 `Saved/LivePatch/Preview` 缓存。正常启动仍使用 Ed25519 正式通道。

演示包包含 256 组、共 768 个严格递增的预签修订，私钥未保存。跳选预设会跳过相应修订。需要重新签发时，在新目录运行 `python Scripts/LivePatch/prepare_preview.py Scripts/LivePatch/Starfall/Starfall.png 新目录`，将生成的 Preview 与 Starfall 分别配套放入 `Plugins/EGLivePatch/Resources/` 和 `Scripts/LivePatch/` 后重新构建演示端与发布台。正式通道的密钥不参与这一流程。

```powershell
python -m pip install "pyinstaller>=6.12,<7"
./Scripts/LivePatch/Build-Publisher.ps1 -OutputDirectory ./Saved/Publisher
python Scripts/LivePatch/test_livepatch.py -v
# 已编译编辑器且资源完整时，使用新的输出目录
python Scripts/LivePatch/test_title_pie.py --out Saved/UE59/StarfallCheck
```

UE 5.9 图形 PIE 测试通过真实按钮启动两局。第一局 6 点时先收到一张损坏的图片，客户端拒绝该候选。重试成功，回菜单确认后第二局为 8 点。第二局中另一次发布也未改变当前余额。只调补给、恢复庭院、重新启用星海三次操作均未重复请求图片。停止服务并重新启动编辑器，已确认的星海与 8 点仍能一起恢复。本次核验属于本机 PIE，不能据此推断公网或其他设备的表现。

## 协议与生效时机

`EGLivePatch` 用同一套解析和验签规则处理随包基线、已确认缓存、本机清单和远端清单。基础修订为 0，沿用战役 DataAsset 的初始崩坏能。1.0 正修订只覆盖下一局的初始崩坏能，范围为 0 到 99，并使用原庭院。1.1 同时签入 `art`（图片的 SHA-256）和 `bytes`（字节数）。没有脚本、二进制补丁或自定义资源路径。

默认不开启网络请求。客户端每 60 秒读取 `Saved/LivePatch/manifest.json`。可在 `DefaultGame.ini` 的 `[/Script/EGLivePatch.EGLivePatchSettings]` 配置 `ManifestURL`，支持 HTTPS 或仅本机回环 HTTP。清单上限 4096 字节，超时 8 秒。图片来自清单所在目录的 `images/<摘要>.png`，超时 20 秒，最大 4 MiB，限非交错 RGB8 横图，320×180 至 2560×1440，宽高比 1.55 至 2.05。客户端先验签、查缓存，再校验图片长度、摘要、格式和解码结果。后台准备完成后才允许确认。

玩家只能在正式世界的主菜单确认当前候选修订。相同修订不得替换内容。较旧修订、过期弹窗、重复确认、写盘失败和对局中的确认都不能改动生效配置。成功写入同目录临时文件并替换 `confirmed.json` 后才发布新的值。战役启动时复制快照。缓存损坏时回退至随包基线，下一次检查仍可接收有效清单。

## 校验

从工程根目录运行下列命令。

```powershell
python -m pip install -r Scripts/LivePatch/requirements.txt
python Scripts/LivePatch/livepatch.py verify
python Scripts/LivePatch/test_livepatch.py -v
```

UE 自动化过滤器为 `ElyGambit.Contract.LivePatch.`。测试向量由独立临时密钥签发，不能被随包公钥接受。Win64 客户端通过 UE 自带的 OpenSSL 验证 Ed25519 签名，并用系统 CNG 校验 SHA-256。发布端使用 Python cryptography。实现参见 [OpenSSL 的 Ed25519 接口](https://docs.openssl.org/1.1.1/man7/Ed25519/) 和 [cryptography 的 Ed25519 接口](https://cryptography.io/en/latest/hazmat/primitives/asymmetric/ed25519/)。

1.0.0-ue59-final 的信任起点在 `Plugins/EGLivePatch/Resources/Ed25519/`，由 32 字节公钥与修订 0 组成。协议版本仍为 1.0。上级目录原有 P-256 公钥与基线作历史测试向量保留。打包与正式加载只使用新目录。旧缓存留在磁盘，其签名不会被新客户端接受。

## 更换发布方

仓库没有私钥。初始基线以一次性密钥签发。自管发布时，先用单独保管的密钥和对应的基线重新构建客户端。以下命令会有意更换工作副本的公钥与基线，仅用于新的发布方。

```powershell
$signer = Join-Path $env:USERPROFILE 'ElyGambit-issuer.pem'
$resources = 'Plugins/EGLivePatch/Resources/Ed25519'
python Scripts/LivePatch/livepatch.py keygen --private $signer
python Scripts/LivePatch/livepatch.py build --private $signer --revision 0 --public "$resources/manifest.pub" --output "$resources/base.json"
python Scripts/LivePatch/livepatch.py verify
```

保管密钥的目录需限制访问，私钥为本地未加密 PKCS8 文件。新规则沿用同一签名密钥。以下例子只产生 1.0 的修订候选。

```powershell
python Scripts/LivePatch/livepatch.py build --private $signer --revision 1 --gold 8 --output Saved/LivePatch/manifest.json
python Scripts/LivePatch/livepatch.py verify --manifest Saved/LivePatch/manifest.json
```

给上述 build 命令增加 `--title Scripts/LivePatch/Starfall/Starfall.png` 即可签发带图的 1.1 清单，图片会写入输出目录的 images 子目录。图片校验完成前不会替换已确认配置。

文件为无 BOM、无尾换行的紧凑 ASCII JSON。外层依次包含 `payload`、`sha256` 和 `signature`。载荷编码为标准 Base64，SHA-256 为小写十六进制，公钥和 64 字节 Ed25519 签名使用标准 Base64。验签使用解码后未经改写的载荷字节。SHA-256 单独计算。
