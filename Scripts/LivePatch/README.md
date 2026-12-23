# 1.0 局间配置

`EGLivePatch` 用同一套解析和验签规则处理随包基线、已确认缓存、本机清单和远端清单。基础修订为 0，沿用战役 DataAsset 的初始崩坏能。正修订只允许覆盖下一局的初始崩坏能，范围为 0 到 99。UI 可读修订号、待确认值和请求状态。

默认不开启网络请求。客户端每 60 秒读取 `Saved/LivePatch/manifest.json`。可在 `DefaultGame.ini` 的 `[/Script/EGLivePatch.EGLivePatchSettings]` 配置 `ManifestURL`，支持 HTTPS 或仅本机回环 HTTP。单次 GET 最多接收 4096 字节，超时 8 秒。该文件只携带规则数据，客户端不会据此下载其他文件或执行程序。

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

文件为无 BOM、无尾换行的紧凑 ASCII JSON。外层依次包含 `payload`、`sha256` 和 `signature`。载荷编码为标准 Base64，SHA-256 为小写十六进制，公钥和 64 字节 Ed25519 签名使用标准 Base64。验签使用解码后未经改写的载荷字节。SHA-256 单独计算。
