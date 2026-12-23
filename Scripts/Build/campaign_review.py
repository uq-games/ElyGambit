"""Build a local review from a specific UE run. No editor, network or asset writes."""
import argparse
import csv
from html import escape
import json
import os
from pathlib import Path
import re
from urllib.parse import quote

ROOT = Path(__file__).resolve().parents[2]
SOURCE = Path(__file__).resolve().parent / "Campaign"
OUT = ROOT / "Saved" / "UE59"
parser = argparse.ArgumentParser()
parser.add_argument("flow", type=Path, help="A FullFlow run directory with its journal")
parser.add_argument("regression", type=Path, help="A Test-UE59 directory with checks.json")
parser.add_argument("standalone", type=Path, help="A standalone capture with opening_00.png")
parser.add_argument("--timing", type=Path, help="Separate clean timing run with opening.csv and frames.json")
args = parser.parse_args()


def read(path):
    return path.read_text(encoding="utf-8-sig")


def href(path):
    return quote(os.path.relpath(path.resolve(strict=True), OUT).replace(os.sep, "/"))


journal = read(args.flow / "FullFlow.log")
seed = re.search(r"route=(\w+) requested_seed=(-?\d+)", journal)
if not seed:
    raise ValueError("FullFlow.log does not contain a route and seed")
checks = json.loads(read(args.regression / "checks.json"))
summary = next(step["outcome"] for step in checks["steps"] if "outcome" in step)
arch = json.loads(read(args.regression / "architecture.json"))
stages, layouts = [json.loads(read(SOURCE / f"DT_{name}.json")) for name in ("CampaignStages", "EnemyFormations")]
names = dict(Chest="宝箱", Eye="眼", Spore="孢子", Flower="花妖", Copy="复制", Boss="侵蚀")
heroes = dict(Elysia="爱莉", Griseo="格蕾修", VillV="维尔薇", Sakura="樱", Eden="伊甸", Mobius="梅比乌斯",
              Aponia="阿波尼亚", FuHua="华", Hua="华", Pardofelis="帕朵", ElysiaHerrscherOfHuman="人律")
awards = dict(re.findall(r'Add\(TEXT\("(\w+)"\),TEXT\("([^"]+)"\)',
                         read(ROOT / "Source/ElyGambit/Private/Data/EGStigmataDefinition.cpp")))
victory = "OUTCOME=natural_victory stage=7 " in journal
restart = "ROUND_TRIP=checked stage=1 " in journal
loss = re.search(r"OUTCOME=natural_defeat stage=(\d+)", journal)
outcome = ("通关并重开" if restart else "第七关胜利") if victory else (f"第 {loss[1]} 关战败" if loss else "未确认通关")
images = [(args.standalone / "opening_00.png", "独立进程 · 标题近景"),
          (args.standalone / "scene.png", "独立进程 · 首战"),
          (args.flow / "02_Preparation.png", "PIE · 开局准备"),
          (args.flow / "03_NaturalVictory.png", "PIE · 胜利结算"),
          (args.flow / "03_NaturalDefeat.png", "PIE · 战败结算"),
          (args.flow / "05_RestartPreparation.png", "PIE · 重新开局")]
gallery = "".join(f'<a href="{href(p)}"><img src="{href(p)}" alt="{label}" loading="lazy"><span>{label} ↗</span></a>'
                  for p, label in images if p.is_file())
tabs, panels = [], []
for n in range(1, 8):
    row = stages[f"Campaign_{n:02d}"]
    formation = layouts[row["Formation"]]
    lineup = formation["Enemies"]
    units = {(e["Cell"]["X"], e["Cell"]["Y"]): e["Pawn"] for e in lineup}
    grid = "".join(f'<span class="{units.get((x,y),"")}">{names.get(units.get((x,y)),"")}</span>'
                   for y in (6, 5, 4) for x in range(7))
    players = {}
    for path, level, x, y in re.findall(rf"stage={n} formation=(\S+) level=(\d+) cell=(\d),(\d)", journal):
        key = path.split(".")[-1].removeprefix("DA_")
        label = heroes.get(key, heroes.get(path.split("/")[4] if path.count("/") >= 4 else "", key))
        players[int(x), int(y)] = f'<span class="friendly">{escape(label)}<i>Lv. {level}</i></span>'
    grid += '<span class="neutral"></span>' * 7
    grid += "".join(players.get((x, y), "<span></span>") for y in (2, 1, 0) for x in range(7))
    entry = re.search(rf"stage={n} enter gold=(\d+) hand=(\d+) pieces=(\d+)", journal)
    fought = re.findall(rf"stage={n} natural_result=(\w+)", journal)
    state = ("胜利" if fought[-1] == "victory" else "战败") if fought else ("已开战" if entry else "无战报")
    if n == 7 and victory:
        state = "胜利"
    if loss and int(loss[1]) == n:
        state = "战败"
    report = f"上阵 {entry[3]} 名 · 手牌 {entry[2]} 张 · 余额 {entry[1]}" if entry else "日志未记录本关开战阵容"
    award = re.search(rf"stage={n} reward=(\w+)", journal)
    if award:
        report += " · 选择「" + escape(awards.get(award[1], award[1])) + "」"
    extra = formation["Extra"]
    variation = (f'低侵蚀移除第 {formation["RemoveIndex"]+1} 名敌人，高侵蚀增援{names[extra["Pawn"]]}'
                 if n < 7 else "终局只配置一个首领，第二阶段由战斗逻辑接管")
    tabs.append(f'<button aria-pressed="{str(n==1).lower()}" aria-controls="s{n}"><b>0{n}</b>{state}</button>')
    hidden = "" if n == 1 else "hidden"
    panels.append(f"""<article id="s{n}" {hidden}><div class="grid">{grid}</div>
    <div><small>第 {n} 关　/　{state}</small><h2>敌方 {len(lineup)} 名 · 等级 {row["Level"]}</h2>
    <p>基础奖励 {row["Income"]}　·　{("常规时限 " + str(row["Seconds"]) + " 秒") if n<7 else "首领独立计时"}</p>
    <p>{variation}。</p><p class="ink">{report}</p></div></article>""")

stats = arch["nonTestTextMatches"]
timing = ""
if args.timing:
    frames = json.loads(read(args.timing / "frames.json"))
    with (args.timing / "opening.csv").open(encoding="utf-8-sig", newline="") as handle:
        last = list(csv.DictReader(handle))[-1]
    if last["phase"] != "ready":
        raise ValueError("Missing opening readiness event")
    timing = f"""<h2>首战采样</h2><p>独立开发进程，1600 × 900，DX12 离屏、无声，种子 27787。
    单独计时，关闭截图和纹理清单，采样 {frames["Seconds"]:.1f} 秒。此处不含进程启动和进入标题前的切图时间。</p>
    <div class="strip"><span>点击到布阵　{float(last["click_s"]):.2f} 秒</span>
    <span>平均　{frames["AverageFPS"]:.1f} FPS</span><span>P95　{frames["P95Ms"]:.1f} ms</span>
    <span>最长帧　{frames["MaxMs"]:.1f} ms</span><a href="{href(args.timing / 'frames.csv')}">逐帧数据 ↗</a></div>"""
html = """<!doctype html><html lang="zh-CN"><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>往世之弈 · 战役复盘</title>
<style>
*{box-sizing:border-box}body{margin:0;background:#151421;color:#f8f1ed;font:16px/1.65 system-ui,'Microsoft YaHei',sans-serif}
main{max-width:1100px;padding:38px 26px 64px;margin:auto}header,nav,footer,.strip{display:flex;gap:16px;align-items:center;justify-content:space-between}
header,footer{color:#d5cbe4;font-size:13px;letter-spacing:.14em}h1,h2,b{font-family:Georgia,'Songti SC',SimSun,serif;font-weight:500}
h1{font-size:clamp(32px,5vw,58px);letter-spacing:.08em;margin:12px 0 4px}h2{font-size:26px;margin:12px 0}
small,.ink,a{color:#f4cfa0}small{letter-spacing:.1em}p{margin:6px 0 10px;color:#d4cbe1}a{text-decoration:none}a:hover{text-decoration:underline}
.strip{border-block:1px solid #494254;padding:14px 0;margin:24px 0 32px;flex-wrap:wrap}nav{gap:4px}
button{color:#ddd6ee;background:#242335;border:0;border-bottom:2px solid transparent;padding:10px 0;cursor:pointer;flex:1}
button b{display:block;font-size:22px}button:hover{background:#34304b}button[aria-pressed=true]{background:#513c56;color:white;border-color:#efc796}
article:not([hidden]){display:grid;grid-template-columns:minmax(0,1.08fr) minmax(0,1fr);gap:5%;align-items:center;padding:28px 0}
.grid{display:grid;grid-template-columns:repeat(7,minmax(0,1fr));gap:3px}.grid span{width:100%;aspect-ratio:1.16;display:grid;place-items:center;background:#242334;font-size:clamp(12px,1.5vw,16px)}
.grid span:nth-child(even){background:#2e2a40}.grid span[class]:not([class=""],.neutral,.friendly){background:#684860;color:#fff2dd;border:1px solid #af8397}
.grid span:is(.Copy,.Boss){background:#763450;border-color:#f0acbb}
.grid span.neutral{background:#343143}
.grid span.friendly{background:#263f58;color:#ddf8ff;border-color:#7895ad;align-content:center;font-size:clamp(10px,1.15vw,14px);line-height:1.3;overflow-wrap:anywhere}
.friendly i{font:11px Georgia;color:#b6def5}article h2{margin-bottom:16px}
section{display:grid;grid-template-columns:repeat(2,1fr);gap:18px;margin:20px 0 32px}
img{width:100%;height:auto;display:block;margin-bottom:6px}section a{font-size:14px}footer{justify-content:flex-start;flex-wrap:wrap;margin-top:24px;letter-spacing:0}
@media(max-width:720px){article:not([hidden]),section{grid-template-columns:1fr;gap:16px}main{padding:22px 14px}header{font-size:11px}button{font-size:12px}.strip{gap:8px}}
</style><main>""" + f"""
<header><span>ELYGAMBIT　/　UE 5.9</span><span>本地开发版　·　战役复盘</span></header>
<h1>往世之弈</h1><p>七关自动战斗　·　{escape(awards.get(seed[1], seed[1]))}路线　·　随机种子 {seed[2]}</p>
<div class="strip"><span>图形实测　<strong>{outcome}</strong></span><span>无渲染回归　{summary['Successful']} / {summary['Total']} 通过</span>
<a href="{href(args.flow/'FullFlow.log')}">查看对局日志 ↗</a></div>
<small>七关布阵　/　选择关卡查看战报</small><p>上方为敌方基础配置，侵蚀增减员另计。下方为实战开战前的我方站位与等级。</p>
<nav aria-label="选择关卡">{''.join(tabs)}</nav>{''.join(panels)}
<p>阵型来自迁移时的配置快照。自动测试负责购买、布阵和奖励选择，战斗由项目 AI 执行。关卡结果取自同一局日志。</p>
<h2>运行画面</h2>
<p>独立进程与编辑器内测试分开采集，点击可打开原图。两者均使用开发构建。</p>
<section>{gallery}</section>
{timing}
<h2>架构迁移进度</h2><p>核心层统一标签、战斗数学和战役表。玩法模块求解避让并读取开局快照，表现与界面模块处理镜头和投影。正式地图仍引用旧主模块。</p>
<p>非测试源码中仍有 {stats["assetPaths"]} 处资源路径、{stats["constructorFinders"]} 处构造器查找、{stats["constructedWidgets"]} 处控件构造匹配。尚未完成全量迁移与 Shipping 验收。</p>
<footer><a href="{href(args.regression/'checks.json')}">回归报告 ↗</a><a href="{href(args.regression/'architecture.json')}">依赖扫描 ↗</a>
<a href="{href(ROOT/'Docs/UE59_Implementation.md')}">实施记录 ↗</a><a href="{href(SOURCE/'DT_EnemyFormations.json')}">阵型快照 ↗</a></footer></main>
""" + """
<script>
const buttons=[...document.querySelectorAll('button')];
for(const button of buttons)button.onclick=()=>{for(const item of buttons){
 item.setAttribute('aria-pressed',String(item===button));
 document.getElementById(item.getAttribute('aria-controls')).hidden=item!==button;
}};
</script></html>"""
(OUT / "Review.html").write_text(html, encoding="utf-8")
print(OUT / "Review.html", outcome)
