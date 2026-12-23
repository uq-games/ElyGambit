"""Reconcile M2 receipts. Measured performance always comes from the screenshot-free run."""
import argparse
import csv
from hashlib import sha256
from html import escape
import json
from pathlib import Path

from profile_release import frame_rows, memory
import math
from release_gate import check, load

SERIES = {"Board": "Cards Textures_Drag Textures_HandHover Textures_HUD Textures_Inspect Textures_Menu Textures_Shop",
          "Campaign": "Textures_Combat Textures_Reward2 Textures_Reward4 Textures_Routes Textures_Boss"}


def evidence(folder):
    gate = load(folder / "gate.json")
    check(gate["architecture_zero"] == 27 and len(gate["development_targets"]) == 2 and
          gate["automation_passed"] >= 108, f"bad build gate {folder}")
    verified = [json.loads(line) for line in (folder / "Textures-Verified.jsonl").read_text("utf-8-sig").splitlines()]
    check(all(not r["changed"] and r["before"] == r["after"] for r in verified), "Texture drift")
    check(len({r["path"] for r in verified}) == len(verified), "Duplicate textures")
    count = 0
    checks = {}
    files = [folder / "gate.json", folder / "Textures-Verified.jsonl"]
    for name in ["Board", "Campaign", "Timing"]:
        root = folder / name
        report = load(root / "Automation/index.json")
        audit = load(root / "profile.json")
        checks[name] = audit["failed_checks"]
        check(audit["mode"] == ("timing" if name == "Timing" else "capture"), f"Mixed sources {root}")
        files.extend([root / "Automation/index.json", root / "profile.json", root / "automation.log",
                      *sorted(root.glob("RunFrames-*.csv"))])
        if name == "Timing":
            check(not audit.get("settlement_compiles"), "Unexpected compilation inside settlement")
        if name != "Board":
            files.append(root / "Textures.csv")
            check(json.loads(json.dumps(memory(root / "Textures.csv"))) == audit["textures"], "Stale texture summary")
        check(report["failed"] == report["notRun"] == 0 and
              all(t["state"] == "Success" for t in report["tests"]) and report["tests"], f"PIE failed {root}")
        if name in SERIES:
            files.append(root / "Sheets/frames.json")
            samples = load(root / "Sheets/frames.json")["samples"]
            check(set(samples) == set(SERIES[name].split()), f"Missing contact series {root}")
            for key, frames in samples.items():
                check(4 <= len(frames) <= 6 and len({f["sha256"] for f in frames}) == len(frames), key)
                for frame in frames:
                    file = root / frame["file"]
                    check(sha256(file.read_bytes()).hexdigest() == frame["sha256"], f"Hash mismatch {file}")
                    count += 1
    data = load(folder / "Timing/profile.json")
    check(data["mode"] == "timing" and not list((folder / "Timing").glob("*.png")), "Not screenshot-free")
    check(all(f"{i}-Settlement" in data["stages"] for i in range(1, 8)), "Not all seven encounters captured")
    proof = {"tests": checks, "frames": count, "sha256": {
        f.relative_to(folder).as_posix(): sha256(f.read_bytes()).hexdigest() for f in files}}
    (folder / "evidence.json").write_text(json.dumps(proof, indent=2) + "\n", "utf8")
    return dict(pass_name=folder.name, profiles=len(verified), samples=count, data=data, checks=checks)


def plot(root, name):
    """Keep every non-empty frame interval, including transitions. Bins display maxima, never means."""
    files = sorted((root / name / "Timing").glob("RunFrames-*.csv"), key=lambda p: p.stat().st_mtime)
    rows = [r for path in files for r in frame_rows(path) if r["ms"] > 0]
    start = rows[0]["utc_ticks"]
    bins, marks = {}, {}
    for r in rows:
        k = (r["utc_ticks"] - start) // 5000000
        bins.setdefault(k, []).append(r)
        if r["phase"] == "Combat":
            marks.setdefault(r["stage"], k)
    width = 900 / (max(bins) + 1)
    top = max(200., max(r["ms"] for r in rows))
    y = lambda ms: 170 - 135 * math.log1p(ms / 8) / math.log1p(top / 8)
    palette = {"Preparation": "#8fe7d1", "Combat": "#a899ff", "Settlement": "#ffc884"}
    xml = ['<svg viewBox="0 0 988 200" width="100%" role="img" aria-label="分段实测帧间隔">',
           '<g font-size="12" fill="#c1bad5">',
           f'<text x="62" y="15">{name}　最大 {max(r["ms"] for r in rows):.1f} ms</text>']
    for ms in (16.67, 33.33, 60, 100, top):
        xml.append(f'<text x="4" y="{y(ms)+4:.2f}">{ms:.1f}</text>'
                   f'<path d="M62 {y(ms):.2f}h900" stroke="#3a344a"/>')
    for k in range(0, max(bins)+1, 120):
        xml.append(f'<text x="{62+k*width:.2f}" y="190">{k//2} s</text>')
    for k, block in bins.items():
        peak = max(block, key=lambda r: r["ms"])
        phase = peak["phase"]
        x, highest = 62+k*width, y(peak["ms"])
        color = "#ff8d91" if phase == "Preparation" and peak["ms"] > 100 else palette.get(phase, "#707587")
        text = f'{k/2:.1f} s · {peak["stage"]} / {phase}　#{peak["frame"]}　{peak["ms"]:.2f} ms'
        xml.append(f'<rect x="{x:.2f}" y="{highest:.2f}" width="{width:.3f}" height="{170-highest:.2f}" '
                   f'fill="{color}"><title>{escape(text)}</title></rect>')
    for stage, k in marks.items():
        x = 62 + k*width
        xml.append(f'<text x="{x:.2f}" y="15">{stage}</text><path d="M{x:.2f} 22V170" stroke="#c1bad5" '
                   'stroke-opacity=".45" stroke-dasharray="1 6"/>')
    return "".join(xml) + "</g></svg>"


def render(root, runs, base):
    last = runs[-1]
    out = ["""<!doctype html><html lang="zh-CN"><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>往世之弈 · 贴图与帧时间</title><style>
:root{color-scheme:dark}body{max-width:1040px;margin:48px auto;padding:0 20px;color:#f2ecff;background:#100e19;
font:16px/1.65 system-ui,"Microsoft Yahei",sans-serif;font-variant-numeric:tabular-nums}
h1,h2{font-weight:600}h1{font-size:28px;margin:0}h2{font-size:20px;margin:38px 0 12px}
a{color:#96e3fa}p,small{color:#c1bad5}strong{color:#ffe2ad}nav{margin:12px 0}
table{width:100%;border-collapse:collapse;white-space:nowrap}th,td{border-bottom:1px solid #3a344a;text-align:right;padding:8px}
th{font-weight:500;color:#c1bad5}td:first-child,th:first-child{text-align:left}section{overflow:auto}
details{padding:9px 0}summary{cursor:pointer;color:#ffe2ad}img{max-width:100%;vertical-align:middle}
.bar{display:flex;background:#282433;height:24px;margin:7px 0 15px}i{display:block}.t{color:#8ee8cb}.f{color:#ffab9f}
</style><main><h1>往世之弈 · 贴图与帧时间</h1>
<nav><a href="index.html">同帧图像对照</a>　<a href="../../LoadPass1217/AfterD/Textures.csv">原始基线</a></nav>
<p>同一台设备的 1920×1080 PIE。七关实战、终幕、重开与返回庭院。帧时间取单独关闭截图的流程，保留超时帧及状态切换边界。</p>"""]
    def table(title, fields, rows):
        out.append(f"<h2>{title}</h2><section><table><thead><tr>")
        out.extend(f"<th>{name}</th>" for name in fields.split())
        out.append("</tr></thead><tbody>")
        for row in rows:
            out.append("<tr>" + "".join(f"<td>{item}</td>" for item in row) + "</tr>")
        out.append("</tbody></table></section>")

    labels = ["UI", "Cards", "FXs", "Characters", "Environments"]
    colors = ["#eb8fbf", "#efa978", "#b494ee", "#7bcfca", "#799ada"]
    rows = [("AfterD", base)] + [(r["pass_name"], r["data"]["textures"]) for r in runs]
    total = rows[-1][1]["resident_mib"]
    out.append(f'<h2>终幕常驻贴图　<strong>{base["resident_mib"]:.2f} → {total:.2f} MiB</strong></h2>')
    out.append("<p>按项目挂载点内具有渲染资源的 UTexture2D 的常驻 mip 求和。设备本地显存还包含渲染目标等分配。")
    out.append(f'本次终幕快照较基线节省 {base["resident_mib"]-total:.2f} MiB。上限 240 MiB。</p>')
    maximum = max(row["resident_mib"] for _, row in rows)
    for name, row in rows:
        out.append(f'{name} · {row["resident_mib"]:.2f} MiB<div class="bar">')
        for label, color in zip(labels, colors):
            v = row["by_category_mib"][label]
            out.append(f'<i style="background:{color};width:{v*100/maximum:.3f}%" title="{label} {v:.2f} MiB"></i>')
        out.append("</div>")
    table("按类别拆分 / MiB", "阶段 数量 UI 卡面 特效 角色 环境 总计",
          [[name, row["count"], *[f'{row["by_category_mib"][k]:.2f}' for k in labels],
            f'{row["resident_mib"]:.2f}'] for name, row in rows])
    for run in runs:
        peak = run["data"].get("project_textures")
        if peak:
            out.append(f'<p>{run["pass_name"]} · 约每半秒采样一次，共 {peak["samples"]} 次。'
                       f'最高观测 {peak["resident_peak_mib"]:.2f} MiB，{peak["texture_count"]} 张，'
                       f'第 {peak["stage"]} 关 {peak["phase"]}，帧号 {peak["frame"]}。</p>')
    work, frames, arrivals, pauses = [], [], [], []
    for run in runs:
        name, data = run["pass_name"], run["data"]
        # Preserve the real arrival time separately from the work accounted inside the prefetch tick.
        transitions = data["transitions"]
        menu = next(i for i, r in enumerate(transitions) if r["scene"] == "Menu")
        board = next(i for i, r in enumerate(transitions) if r["phase"] == "Preparation")
        boot = next(i for i, r in enumerate(transitions) if r["scene"] == "Opening")
        restart = next(i for i, r in enumerate(transitions) if i > board and r["phase"] == "Loading" and r["stage"] == 1)
        reentry = next(i for i, r in enumerate(transitions) if i > restart and r["phase"] == "Preparation")
        elapsed = lambda first, end: f'{(transitions[end]["utc"] - transitions[first]["utc"]) / 1e7:.3f}'
        arrivals.append([name, elapsed(0, menu), elapsed(boot, board),
                         f'{sum(t.get("seconds", 0) for t in transitions[boot:board] if t["scene"] == "Loading"):.3f}',
                         elapsed(restart, reentry)])
        after = transitions[reentry]["utc"]
        sample = [r for path in (root / name / "Timing").glob("RunFrames-*.csv") for r in frame_rows(path)
                  if r["utc_ticks"] >= after and r["phase"] == "Preparation" and r["paused"]]
        check(sample, f"Missing post-restart pause in {name}")
        slowest = max(sample, key=lambda row: row["ms"])
        pauses.append([name, len(sample), sample[0]["frame"], slowest["frame"], f'{slowest["ms"]:.2f}',
                       f'{max(r["load_ms"] for r in sample):.3f}',
                       f'{(max(r["used_local"] for r in sample)-sample[0]["used_local"])/1048576:.3f}'])
        peak = data["load_ceiling"]
        prep = data["phases"]["Preparation"]
        work.append([name, f'{peak["Menu"]["max_ms"]:.3f}', f'{peak["Preparation"]["max_ms"]:.3f}',
                     prep["over_100"], f'{data["drag_work"]} / {data["drag_frames"]}',
                     data["settlement_work"], len(data["settlement_compiles"]), data["over_budget_frames"]])
        for k, cn in [("Opening", "开场"), ("Preparation", "备战"), ("Combat", "战斗"), ("Settlement", "结算")]:
            s = data["phases"][k]
            frames.append([f"{name} · {cn}", *[s[n] for n in
                          ["frames", "seconds", "fps", "p50_ms", "p99_ms", "max_ms", "over_60"]]])
    table("PIE 世界内场景切换 / s", "阶段 首帧到标题 开场到首局备战 其中加载幕 重开到备战", arrivals)
    out.append("<p>按世界内帧记录的 UTC 时间差统计。开场包含已制作的镜头时长。编辑器启动、Shader 启动缓存与独立包冷启动另计。</p>")
    table("分帧预载 / ms", "阶段 标题峰值 备战峰值 备战整帧>100 拖拽有负载/样本 结算有负载 结算编译 池超额帧", work)
    out.append("<small>标题和备战峰值只计项目预加载调度开销。下表按实测帧间隔统计，包含引擎异步任务、渲染和系统等待。</small>")
    table("实测帧时间 / ms", "阶段 样本 秒 FPS P50 P99 最大 >60", frames)
    table("重开至返回庭院 · 暂停区间", "阶段 暂停帧数 首帧 最慢帧 耗时/ms 预载峰值/ms 本地显存增量/MiB", pauses)
    out.append("<small>保留暂停的全部帧。显存增量取区间峰值与首帧之差，涵盖整个进程的本地显存，不能作为单张贴图或特定资源的分配记录。</small>")
    out.append("<h2>七关全流程峰值 / ms</h2><p>每 0.5 秒取最慢一帧，纵轴采用对数刻度，虚线标记各关开战。悬停查看原始帧号。</p>"
               '<p><span class="t">● 备战</span>　<span class="f">● 备战超过 100 ms</span>　'
               '<span style="color:#a899ff">● 战斗</span>　<strong>● 结算</strong>　<span style="color:#999cb4">● 其余阶段</span></p>')
    for run in runs:
        out.append(plot(root, run["pass_name"]))
    out.append("<h2>原始记录</h2>")
    for run in runs:
        name, data = run["pass_name"], run["data"]
        cls = "f" if data["failed_checks"] else "t"
        out.append(f'<p>{name}　<span class="{cls}">{escape(" / ".join(data["failed_checks"]) or "性能检查通过")}</span>　'
                   f'{run["samples"]} 张连拍 · {run["profiles"]} 份贴图配置</p>')
        for href, label in [("evidence.json", "证据索引"), ("gate.json", "编译与契约"), ("Textures-Verified.jsonl", "冷载回读"),
                            ("Timing/profile.json", "统计明细"), ("Timing/spikes.csv", "慢帧"),
                            ("Timing/Textures.csv", "贴图"), ("Timing/automation.log", "引擎日志")]:
            check((root / name / href).is_file(), href)
            out.append(f'<a href="{name}/{href}">{label}</a>　')
    out.append("<h2>界面局部 · 按轮次从左到右</h2><p>首列为历史 BoardH 或 AfterD，后接各轮原图的相同区域。点击展开 1∶1 像素裁切。局部边缘的数值只用于排查模糊和混叠，不代表美术评分。</p>")
    folder = root / last["pass_name"] / "Detail"
    with (folder / "detail.csv").open(encoding="utf-8-sig") as f:
        for item in dict.fromkeys(r["name"] for r in csv.DictReader(f)):
            href = folder / (item.replace(" ", "_") + ".png")
            check(href.is_file(), item)
            out.append(f'<details><summary>{escape(item)}</summary><img alt="{escape(item)}" '
                       f'src="{href.relative_to(root).as_posix()}"></details>')
    out.append("</main></html>")
    (root / "Budget.html").write_text("\n".join(out), encoding="utf8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("root", type=Path)
    parser.add_argument("--strict", action="store_true")
    arg = parser.parse_args()
    baseline = memory(arg.root.parents[1] / "LoadPass1217/AfterD/Textures.csv")
    reports = [evidence(p) for p in sorted(arg.root.glob("Pass[1-9]*")) if (p / "Timing/profile.json").is_file()]
    check(reports, "No timing results")
    render(arg.root, reports, baseline)
    print(arg.root / "Budget.html", len(reports), "passes", reports[-1]["data"]["failed_checks"])
    if arg.strict:
        check(len(reports) >= 2 and not any(reports[-1]["checks"].values()), "M2 needs a verified rework")
        check(reports[-1]["data"].get("project_textures", {}).get("samples", 0) > 0,
              "Missing in-run project texture observations")
        check(reports[-1]["profiles"] == len(load(Path(__file__).resolve().parents[1] / "Optimization/ReleaseTextures.json")),
              "Texture cold read does not cover the entire profile")

