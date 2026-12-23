"""Draw original-pixel crops of each flying prop following the logged component.
No rendered overlay on the evidence itself. Clicking opens the full PIE capture.
"""
import argparse
from hashlib import sha256
from html import escape
import json
import math
import re
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
ROWS = (
    ('Hero.Elysia.Projectile', 'Prism', '爱莉希雅  ·  花瓣箭'),
    ('Hero.Elysia.Charged', 'Prism', '爱莉希雅  ·  蓄力'),
    ('Hero.Elysia.Bounce', 'Prism', '爱莉希雅  ·  折射'),
    ('Hero.Human.Arrow', 'Ocean', '人之律者  ·  星矢'),
    ('Hero.Human.Bow', 'Ocean', '人之律者  ·  弓矢'),
    ('Hero.VillV.Burst', 'Prism', '维尔薇  ·  连射'),
    ('Hero.VillV.Cannon', 'Prism', '维尔薇  ·  主炮'),
    ('Hero.Mobius.Projectile', 'Forge', '梅比乌斯  ·  毒牙'),
    ('Hero.Pardo.Throw', 'Forge', '帕朵  ·  环刃'),
    ('Hero.Pardo.Leap', 'Forge', '帕朵  ·  扑击'),
    ('Hero.Griseo.Projectile', 'Canvas', '格蕾修  ·  水彩铺地'),
    ('Hero.Eden.Projectile', 'Canvas', '伊甸  ·  枪口和弦'),
    ('Hero.Aponia.Projectile', 'Prism', '阿波尼亚  ·  蝶翼天雷'),
    ('Combat.Projectile', 'Shared', '通用  ·  冰棱'),
    ('Monster.Eye.Blast', 'Shared', '怪眼  ·  灼穿'),
    ('Boss.Corruption.Basic', 'Enrage', '侵蚀  ·  棘刺'),
)
X, Y, W, H = 20, 64, 232, 194


def refraction(frame):
    """Sample the 19x19 centre of the native Prism ricochet crop."""
    # These masks use the board camera and the rose/violet palette of the
    # reflected projectile. A large red stroke is the enemy HP fill.
    patch = frame.crop((W//2-9, H//2-9, W//2+10, H//2+10))
    pixels = [patch.getpixel((i,j)) for i in range(19) for j in range(19)]
    return {
        'red': sum(r>127 and g<95 and b<92 and r>1.7*g for r,g,b in pixels),
        'crystal': sum(b-r>=8 and b>198 and b-g>=32 for r,g,b in pixels),
    }


def check_refraction(points):
    if len(points) != 5:
        raise ValueError("Ricochet sample count")
    # Contact may be partly inside either target. The middle of the arc
    # must cross between the two bars instead of disappearing behind them.
    if any(p['red']>30 or p['crystal']<60 for p in points[2:4]):
        raise ValueError(f"Ricochet obstructed or lost at the crest: {points}")


def capture(path, key, scene):
    group = scene + '_' + key.removeprefix('Hero.').removeprefix('Boss.').replace('.', '_')
    folder = path / scene
    shots = json.loads((folder/'Details/exposures.json').read_text('utf8'))[group]['samples']
    if list(shots) != ['01','02','03','04','05']:
        raise ValueError(group)
    for i, shot in shots.items():
        name = group + '_' + i + '.png'
        image = folder / name
        if shot['file'] != name or sha256(image.read_bytes()).hexdigest() != shot['sha256']:
            raise ValueError(image)
        x, y = round(shot['x']) - W//2, round(shot['y']) - H//2
        with Image.open(image) as source:
            if source.size != (1920, 1080) or x < 0 or y < 0 or x+W>1920 or y+H>1080:
                raise ValueError((name,x,y))
            yield source.crop((x,y,x+W,y+H)).convert('RGB'), image.relative_to(path).as_posix(), shot['age']


def run(root, font):
    models = json.loads((HERE/'Flight.json').read_text('utf8'))
    if len(models) != len(ROWS) or set(models) != {k for k,_,_ in ROWS}:
        raise ValueError("Coverage of flight manifest changed")
    folder = root / 'Projectiles'
    folder.mkdir(exist_ok=True)
    title, details = (ImageFont.truetype(font, sz) for sz in (23, 17))
    page = ['''<!DOCTYPE html><html lang="zh"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>往世之弈 · 攻击轨迹五帧</title>
<style>
body{font:16px system-ui,"Microsoft Yahei";background:#110e1b;color:#dfdee6;margin:auto;padding:4vw;max-width:1224px}
h1{font-size:clamp(28px,4vw,46px);color:#ffe4bd;font-weight:600;letter-spacing:.07em;margin:.5em 0}
h2{font-size:20px;color:#ffe4bd;margin:0}section{padding:1.4em 0;border-top:1px solid #65516e}
p,span{font-size:15px;color:#c5b9d6;font-weight:400;margin:.55em 0 1.5em;line-height:1.7}
small{font:13px ui-monospace,monospace;color:#ebba9e;letter-spacing:.12em}
div{display:flex;gap:8px;overflow:auto;padding:7px 0}img{display:block;max-width:none;border-radius:4px}
a{color:inherit;text-decoration:none}a:focus-visible,a:hover{outline:2px solid #ffe4bd}span{display:block;text-align:center;margin:.45em 0 0;font:13px monospace}
</style><small>ELYGAMBIT &nbsp; / &nbsp; FLIGHT STUDIES</small><h1>攻击轨迹五帧</h1>
<p>每一格取自 1920 × 1080 实机 PIE。裁切框跟随表现组件，保留原始像素与遮挡。展开型攻击以当前可见段中点为中心。时间为特效出现后的秒数。点开任一格查看棋盘全景。</p>''']
    bounce = []
    for number,(key,scene,caption) in enumerate(ROWS):
        n = number % 4
        if n == 0:
            sheet = Image.new('RGB', (2*X + 5*W+4*8,4*(Y+H)+24), '#171324')
            d = ImageDraw.Draw(sheet)
        base = n*(Y+H)
        display = f"{number+1:02d}     {caption}"
        code = models[key]['name'].removeprefix('SM_Flight_')
        d.text((X,base+18),display,font=title,fill='#ffe5bb')
        d.text((sheet.width-X,base+24),key+'    /    '+code,font=details,fill='#c8bfdb',anchor='ra')
        page.append(f'<section><h2>{escape(display)}</h2><p>{escape(key)} &nbsp; / &nbsp; {escape(code)}</p><div>')
        for col,(crop,link,age) in enumerate(capture(root,key,scene)):
            if key == 'Hero.Elysia.Bounce':
                bounce.append(refraction(crop))
            sheet.paste(crop,(X + col*(W+8),base+Y))
            small = f'{number+1:02d}-{col+1}.png'
            crop.save(folder/small)
            page.append(f'<a href="../{link}"><img src="{small}" alt="{caption} · {col+1}" width="{W}" height="{H}"><span>{age:.3f} s</span></a>')
        page.append('</div></section>')
        if n == 3:
            sheet.save(folder/f'Flight-{number//4 + 1}.png')
    (folder/'Refraction.json').write_text(json.dumps(bounce, indent=2)+'\n','utf8')
    check_refraction(bounce)
    (folder/'index.html').write_text('\n'.join(page) + '</html>\n','utf8')
    print(len(ROWS),'flight paths',len(ROWS)*5,'native shots')


def check_wing(name, degrees, five):
    if not 0 < degrees <= 45 or sorted(five) != ["01","02","03","04","05"]:
        raise ValueError(f"Incomplete wing samples {name}")
    minimum = math.cos(math.radians(degrees)) - .0001
    if not all(minimum <= n <= 1.0001 for n in five.values()):
        raise ValueError(f"Bank lost the broad side {name} {five}")


def wings(root):
    cues = json.loads((HERE.parent/"Cues.json").read_text("utf8"))
    limits = {tag.removeprefix("GameplayCue."): cue["appearance"]["bankLimitDegrees"]
              for tag, cue in cues.items() if cue["appearance"].get("bankLimitDegrees")}
    report = {}
    for key, scene, _ in ROWS:
        if key not in limits:
            continue
        kind = key.removeprefix("Hero.").removeprefix("Boss.").replace(".", "_")
        stem = f"FX wing={scene}_{kind}_"
        log = (root/scene/"automation.log").read_text("utf8",errors="replace")
        pts = re.findall(re.escape(stem) + r"(\d\d) facing=(-?[0-9.]+)", log)
        if len(pts) != 5:
            raise ValueError(f"Expected five unambiguous wing observations {stem}")
        sample = {i:float(f) for i,f in pts}
        check_wing(key, limits[key], sample)
        report[key] = dict(degrees=limits[key], dot=sample)
    if len(report) < 2 or set(report) != set(limits):
        raise ValueError("Missing banked profiles")
    (root/"Wings.json").write_text(json.dumps(report, indent=2)+"\n","utf8")
    print(len(report), "winged profiles kept in view")


if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('root',type=Path)
    p.add_argument('--font',default='C:/Windows/Fonts/msyhbd.ttc')
    p.add_argument('--strict-wings',action='store_true')
    args = p.parse_args()
    if args.strict_wings:
        wings(args.root)
    run(args.root,args.font)
