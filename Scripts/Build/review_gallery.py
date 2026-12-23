"""Make a portable A/B viewer alongside raw UE captures. No image modification."""
import argparse
import json
import re
import os
from pathlib import Path
from html import escape

HTML = """<!doctype html>
<html lang="zh-Hans"><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>往世之弈 · __NAME__ 实机复盘</title>
<style>
*{box-sizing:border-box}
:root{color-scheme:dark;--gold:#f1d4a2;--edge:#443946;--muted:#bfb7cc;--mint:#98dcda}
body{margin:0 auto;max-width:2300px;color:#f4eef7;background:#12121b;font:16px/1.5 system-ui,"Microsoft YaHei",sans-serif}
header,main,footer{margin:1.5rem clamp(1rem,3vw,4rem)}
header,.tools,.passes,.shots{display:flex;gap:.6em;align-items:center;flex-wrap:wrap}
header{border-bottom:1px solid var(--edge);padding-bottom:1.2rem;justify-content:space-between}
header a,.token{display:inline-block;color:var(--muted);text-decoration:none;padding:.3rem .6rem;border-radius:.3rem}
header a[aria-current]{color:var(--gold);background:#39313a}
header a:hover{color:white}header a:first-child{margin-left:-.5rem}
h1,p,figure{margin:0}h1{font:550 clamp(20px,2.3vw,32px)/1.35 "Microsoft YaHei",sans-serif}
small,footer,.quiet{color:var(--muted);font-size:14px}
.tools{margin:.9rem 0}.tools>label{white-space:nowrap}
select,button,input{border:1px solid #57495c;border-radius:6px;min-height:40px;padding:8px 12px;background:#222232;color:inherit;font-size:15px;cursor:pointer}
select,input{max-width:100%}input{cursor:text;background:#191a24}
#series{flex:1 1 22em;min-width:0;max-width:47em}
#filter{width:min(260px,100%)}#frames{margin:1rem 0}
button:hover:enabled,button[aria-pressed=true]{color:#211922;background:var(--gold);border-color:var(--gold)}
button:disabled{opacity:.5;cursor:default}
button:focus-visible,a:focus-visible,input:focus-visible,select:focus-visible{outline:2px solid var(--mint);outline-offset:2px}
.pair{display:grid;gap:clamp(14px,1.4vw,40px);grid-template-columns:1fr 1fr;align-items:start}
.pair.single{grid-template-columns:minmax(0,1fr)}
.single>article+article{display:none}
article{min-width:0;border-top:2px solid var(--gold)}
article+article{border-top-color:var(--mint)}
.passes{margin:.75em 0;color:var(--gold)}
article+article .passes{color:var(--mint)}
.passes b{font-size:15px;font-weight:550}article select{color:#f3eff7}
.passes small{margin-left:auto;font-variant-numeric:tabular-nums}
img{display:block;width:100%;height:auto;background:#191725;object-fit:contain}
figcaption{padding:.7em 0;font:13px/1.5 ui-monospace,Consolas,monospace;color:#ecc7b9;overflow-wrap:anywhere}
a{color:var(--gold)}footer{border-top:1px solid var(--edge);padding:.85em 0}
@media(max-width:1000px){.pair{grid-template-columns:1fr}}
@media(max-width:720px){#series{order:-1;flex-basis:100%}#filter{width:100%}header nav{width:100%;line-height:1.9}
header a{font-size:14px;padding-inline:.4em}.passes small{margin-left:0}.tools button,.shots button{padding:.45rem .65rem}}
</style>
<body>
<header>
 <div><small>ELYGAMBIT　 /　 1080p PIE</small><h1>__TITLE__</h1></div>
 <nav aria-label="阶段">__NEIGHBORS__</nav>
</header>
<main>
<div class="tools">
 <input type="search" id="filter" placeholder="输入中文名或分项" aria-label="搜索角色或分项" autocomplete="off">
 <select id="category" aria-label="分组"></select>
 <button id="clear">清除筛选</button>
 <small id="count" role="status"></small>
</div>
<div class="tools">
 <button id="back" aria-label="上一项">↑</button>
 <select id="series" aria-label="分项"></select>
 <button id="next" aria-label="下一项">↓</button>
</div>
<nav class="shots" id="frames" aria-label="接触表或原始帧"></nav>
<div class="pair" id="pair"><article id="left"></article><article id="right"></article></div>
</main>
<footer>点击图像查看原文件。↑ ↓ 切换分项，← → 切换视图或原始帧。左右按采样次序对照。连拍包含受控场景，游戏线程和渲染线程可能相差一帧。帧率和自然对局需单独查阅测量记录。</footer>
<script>
const data=__DATA__, labels=__LABELS__, groups=__GROUPS__;
const keys=Object.keys(data);
const by=id=>document.getElementById(id);
const choose=by("series"), panels=[by("left"),by("right")];
const frameNav=by("frames"), category=by("category"), query=by("filter");
const views={Sheets:"全幅连拍",Inspect:"区域细看",Details:"细节连拍",BoardDetail:"棋盘细节",Hand:"弓手",Hands:"部件",Seat:"炮座",Glide:"滑行",Knight:"骑士"};
const group=k=>k.split("_")[0];
const route=()=>decodeURIComponent(location.hash.slice(1));
category.add(new Option("所有分组",""));
for(const k of new Set(keys.map(group)))category.add(new Option(groups[k]||k,k));
let mode=new URLSearchParams(location.search).get("view")||"Sheets";
function apply(el){
 const key=choose.value, select=el.querySelector("select");
 const catalog=data[key][select.value];
 const file=catalog[mode]||catalog.Sheets;
 const a=el.querySelector("a");
 a.href=file;a.firstChild.src=file;a.firstChild.alt=select.value+"  "+(labels[key]||key);
 el.querySelector("figcaption").textContent=file;
 const time=catalog.times?.[Number(mode)-1];
 el.querySelector("small").textContent=(time!=null?time+" ms · ":"")+catalog.note+(catalog[mode]?"":" · 此轮无该视图，显示全幅");
}
function view(key){
 mode=key;
 for(const el of panels)if(!el.hidden)apply(el);
 for(const btn of frameNav.children)btn.setAttribute("aria-pressed",btn.value===key);
}
function change(){
 const entry=data[choose.value];
 frameNav.replaceChildren();
 by("pair").hidden=!entry;
 by("pair").style.display=entry?"":"none";
 choose.disabled=!entry;by("back").disabled=by("next").disabled=choose.length<2;
 if(!entry){by("count").textContent="没有匹配项";return}
 const passes=Object.keys(entry);
 by("pair").classList.toggle("single",passes.length===1);
 const available=new Set(passes.flatMap(p=>Object.keys(entry[p])));
 for(const k of available){
  if(!(k in views)&&!/^\\d\\d$/.test(k))continue;
  const btn=document.createElement("button");btn.value=k;
  btn.textContent=views[k]||k;btn.onclick=()=>view(k);frameNav.append(btn);
 }
 panels.forEach((el,i)=>{
  const previous=el.querySelector("select")?.value;
  el.hidden=passes.length===1&&i===1;
  if(el.hidden){el.replaceChildren();return}
  const pinned=el.dataset.pinned==="1"&&passes.includes(previous);
  el.innerHTML='<div class="passes"><b></b><select aria-label="轮次"></select><small></small></div><figure><a target="_blank" rel="noopener"><img></a><figcaption></figcaption></figure>';
  el.querySelector("b").textContent=passes.length===1?"单轮记录":i?"复查":"对照";
  const sel=el.querySelector("select");
  for(const pass of passes)sel.add(new Option(pass,pass));
  sel.value=pinned?previous:passes[i?passes.length-1:0];
  el.dataset.pinned=pinned?"1":"0";
  sel.onchange=()=>{el.dataset.pinned="1";apply(el)};
 });
 by("count").textContent=(choose.selectedIndex+1)+" / "+choose.length+" 项 · "+passes.length+" 轮";
 if(route()!==choose.value)location.replace("#"+encodeURIComponent(choose.value));
 view(available.has(mode)?mode:"Sheets");
}
function filter(preferred){
 const key=preferred||choose.value;
 const text=query.value.trim().toLocaleLowerCase().split(/\\s+/);
 choose.replaceChildren();
 for(const k of keys){
  if(category.value&&group(k)!==category.value)continue;
  const full=((labels[k]||"")+" "+k).toLocaleLowerCase();
  if(text.every(w=>full.includes(w)))choose.add(new Option(labels[k]||k,k));
 }
 if([...choose.options].some(o=>o.value===key))choose.value=key;
 change();
}
function step(n){
 if(!choose.length)return;
 choose.selectedIndex=(choose.selectedIndex+n+choose.length)%choose.length;
 change();
}
function reset(k){
 query.value="";category.value="";
 for(const el of panels)el.dataset.pinned="0";
 filter(k);
}
by("next").onclick=()=>step(1);by("back").onclick=()=>step(-1);choose.onchange=change;
query.oninput=category.onchange=()=>filter();
by("clear").onclick=()=>reset(choose.value);
addEventListener("hashchange",()=>{if(route()!==choose.value&&keys.includes(route()))reset(route())});
document.onkeydown=e=>{
 if(["INPUT","SELECT"].includes(e.target.tagName)||!e.key.startsWith("Arrow")||!choose.length||e.altKey||e.metaKey||e.ctrlKey)return;
 e.preventDefault();
 if(e.key==="ArrowUp"||e.key==="ArrowDown")step(e.key==="ArrowDown"?1:-1);
 else{
  const frames=[...frameNav.children],i=frames.findIndex(b=>b.value===mode);
  frames[(i+(e.key==="ArrowRight"?1:-1)+frames.length)%frames.length].click();
 }
};
reset(route());
</script></body></html>"""


STAGES = dict(M1="动作与跳字", M2="贴图与显存", M3="战斗演出", M4="结算与侵蚀", M5="刻印与选择")
GROUPS = dict(Idle="未选", Hover="悬停", Selected="选中", Hold="长按", Flash="确认", Imprint="棋盘落印",
              Proc="受控战斗", Trigger="通知预览", Pressure="侵蚀面板", Shop="商店", Victory="胜利", Defeat="战败",
              Cadence="节奏", Focus="部件", Motion="移动与动作", Cards="卡面", Textures="贴图",
              Unity="英桀同心实战", Story="因你而在的故事实战", OriginFlower="光辉矢愿实战",
              Abyss="侵蚀之律者", Enrage="狂暴", Mirror="幻象", Shared="通用与怪物")


def review_names(root, rows):
    if root.name == "M5":
        return signet_titles(rows)
    data = json.loads((Path(__file__).parent / "Campaign/Catalog.json").read_text("utf8"))
    actors = {k.rsplit("_", 1)[-1]: v["fields"]["DisplayName"] for k, v in data.items() if k.startswith("Heroes/")}
    words = dict(Gatling="机枪", Cannon="重炮", Basic="普攻", Attack="普攻", Ultimate="大招", Impact="命中",
                 Contact="落点", Projectile="弹道", Lightning="雷击", Verdict="审判", Evasion="闪避", Evade="闪避", Glide="滑行", Move="移动",
                 Allies="我方", Enemy="敌军", Mimic="拟态", Death="死亡", Blend="混出", React="受击",
                 Barrier="屏障", Revive="复活", Phase2="二阶段", Weakness="弱点", Bubble="泡泡", Leap="跃起",
                 Hold="战后停顿", Challenge="蓄力", Flight="飞行", Hit="命中", Recover="收尾",
                 High="失控", Low="回落", Deep="深蚀", Preview="档位预览", Open="打开",
                 Clean="恢复原卡", Hover="悬停拒购", Missed="未命中", Safe="安全", Tainted="侵蚀之律者 · 污染",
                 Sold="逐火之蛾卡背", Menu="庭院", Combat="战斗", Boss="首领", Routes="路线", Shop="商店",
                 Inspect="检视", Drag="拖牌", HandHover="手牌", Reward2="第二关刻印", Reward4="第四关刻印")
    labels = {}
    for key in rows:
        tokens = key.split("_")
        parts = [actors.get(t) or words.get(t) for t in tokens[1:]]
        if root.name in ("M2", "M4", "ClarityB"):
            parts.insert(0, GROUPS.get(tokens[0]))
        if key in {"Prism_Aponia_Projectile", "Canvas_Griseo_Projectile", "Canvas_Eden_Projectile"}:
            parts.append({"Aponia": "落雷", "Griseo": "地面水彩", "Eden": "和弦"}[tokens[1]])
        caption = " · ".join(dict.fromkeys(p for p in parts if p))
        if caption:
            labels[key] = f"{caption}    /    {key}"
    if root.name == "ClarityB":
        labels.update(signet_titles(rows))
    return labels


def stage_links(root):
    anchors = []
    for ident, name in STAGES.items():
        if ident == root.name or (root.parent / ident / "index.html").is_file():
            current = ' aria-current="page"' if ident == root.name else ""
            anchors.append(f'<a href="../{ident}/index.html"{current}>{ident} {name}</a>')
    return "".join(anchors)


def signet_titles(keys):
    choices = json.loads((Path(__file__).parent / "Campaign/Catalog.json").read_text("utf8"))
    titles = {k.rsplit("_", 1)[-1]: v["fields"]["DisplayName"]
              for k, v in choices.items() if k.startswith("Stigmata/")}
    titles.update(Helix3="螺旋 · 三枚", Helix2="螺旋 · 两枚", Helix1="螺旋 · 一枚",
                  Stack="无限 · 第二层", Leech="鏖灭 · 吸血", Switch="戒律 · 更换目标",
                  Ripple="黄昏街 · 护盾受击", Salvo="螺旋 · 弹药消耗", Reward="黄昏街 · 首杀金币")
    phases = dict(Idle="未选", Hover="悬停", Selected="选中", Hold="长按", Flash="铭刻确认",
                  Imprint="棋盘落印", Proc="受控战斗", Trigger="通知预览")
    labels = {}
    for key in keys:
        phase, _, name = key.partition("_")
        if phase in phases and name in titles:
            labels[key] = f"{phases[phase]}   ·   {titles[name]}    /    {key}"
    return labels


def build(root, baselines=()):
    rows = {}
    # Previous milestones share the same evidence tree. Keep their links relative so that
    # the full archive is portable without copying a second set of full-resolution captures.
    folders = []
    for folder in baselines:
        if not list(folder.rglob("Sheets/frames.json")):
            raise ValueError(f"No baseline captures: {folder}")
        folders.append(("改动前", folder))
    passes = [folder for folder in root.glob("Pass*") if re.fullmatch(r"Pass\d+", folder.name)]
    folders.extend((item.name, item) for item in sorted(passes, key=lambda p: int(p.name[4:])))
    for label, folder in folders:
        rejected = folder / "RejectedScan.json"
        warnings = json.loads(rejected.read_text("utf-8-sig"))["candidates"] if rejected.is_file() else {}
        report = folder / "review.json"
        stats = json.loads(report.read_text("utf8")) if report.exists() else {}
        for index in sorted(folder.rglob("Sheets/frames.json")):
            if any(part.startswith("Rejected") for part in index.relative_to(folder).parts):
                continue
            shot = index.parents[1]
            group = stats.get(shot.name, {})
            outcome = shot / "outcome.json"
            run = json.loads(outcome.read_text("utf-8-sig")) if outcome.is_file() else {}
            route = run["Route"] if run.get("Scenario") == "Natural" else None
            incomplete = not run and (shot / "NumberBounds.csv").is_file()
            if incomplete:
                # A rejected HUD report stops the campaign check before outcome.json.
                # Keep these raw frames for comparison without inventing a passing receipt.
                log = (shot / "automation.log").read_text("utf8", errors="replace")
                requested = set(re.findall(r"-EGBalanceRoute=(\w+)", log))
                if len(requested) != 1:
                    raise ValueError(f"Ambiguous action review route: {index}")
                route = requested.pop()
            signets = shot / "signets.json"
            gestures = json.loads(signets.read_text("utf8"))["samples"] if signets.is_file() else {}
            for series, frames in json.loads(index.read_text("utf8"))["samples"].items():
                entry = {}
                for catalog in ("Sheets", "BoardDetail", "Details", "Inspect", "Hand", "Hands", "Seat", "Glide", "Knight"):
                    sheet = shot / catalog / (series + ".jpg")
                    if sheet.exists():
                        entry[catalog] = Path(os.path.relpath(sheet, root)).as_posix()
                for i, frame in enumerate(frames, 1):
                    path = shot / frame["file"]
                    if not path.is_file():
                        raise FileNotFoundError(path)
                    entry[f"{i:02d}"] = Path(os.path.relpath(path, root)).as_posix()
                action = group.get("actions", {}).get(series)
                entry["note"] = (f'起播 {action["rate_at_start"]:.2f}× · 采样窗口 {action["sample_span"]:.2f} s'
                                 if action else f"{len(frames)} 帧")
                if series in gestures:
                    times = gestures[series]
                    entry["times"] = [round(t*1000) for t in times]
                    entry["note"] = f"{len(frames)} 帧 · {times[0]*1000:.0f} 至 {times[-1]*1000:.0f} ms"
                if incomplete:
                    entry["note"] += " · 未通过全程门禁"
                if warnings:
                    matches = sum((shot / frame["file"]).relative_to(folder).as_posix() in warnings for frame in frames)
                    entry["note"] += " · 本轮因红字未通过"
                    if matches:
                        entry["note"] += f" · 本组 {matches} 帧"
                key = f"{route}_{series}" if route else series
                if "Sheets" not in entry or label in rows.get(key, {}):
                    raise ValueError(f"Missing sheet or duplicate series: {index} {series}")
                rows.setdefault(key, {})[label] = entry
    if not rows:
        raise ValueError("No numbered PIE contact sheets")
    payload = json.dumps(dict(sorted(rows.items())), ensure_ascii=False).replace("<", r"\u003c")
    labels = json.dumps(review_names(root, rows), ensure_ascii=False).replace("<", r"\u003c")
    html = HTML.replace("__LABELS__", labels).replace("__NAME__", escape(root.name)).replace("__DATA__", payload)
    html = html.replace("__GROUPS__", json.dumps(GROUPS, ensure_ascii=False))
    html = html.replace("__TITLE__", escape("B 方案　战斗、刻印与跳字" if root.name == "ClarityB" else root.name + "　" + STAGES.get(root.name, "连拍复查")))
    html = html.replace("__NEIGHBORS__", stage_links(root))
    (root / "index.html").write_text(html, encoding="utf8")
    print(root / "index.html", len(rows), "series")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("folder", type=Path)
    parser.add_argument("--baseline", action="append", type=Path, default=[],
                        help="A previous capture directory to compare with the local passes.")
    args = parser.parse_args()
    build(args.folder, args.baseline)
