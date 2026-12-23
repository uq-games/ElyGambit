"""Check tile contrast on actual 1080p footage. Keep both pools of samples on
unoccupied tiles, below any bars. Read gamma-encoded channels as a screenshot
proxy for perception, not a luminance measurement in cd/m².
"""
from pathlib import Path
from argparse import ArgumentParser
import json
import numpy as np
from PIL import Image


def sample(arr, x, y):
    pool = arr[y-20:y+20,x-25:x+25]
    v = pool @ np.array([.2126, .7152, .0722])
    rgb = np.median(pool, axis=(0,1)).tolist()
    return dict(center=[x,y], median=rgb, luma=round(float(np.median(v)),2),
                spread=round(float(np.percentile(v,90)-np.percentile(v,10)),2))


def board(file):
    with Image.open(file) as im:
        if im.size != (1920,1080):
            raise ValueError("Native samples only")
        a = np.array(im.convert('RGB'),dtype=np.float32)
    out = {}
    for row,x1,x2,y in [('near',850,1010,657),('far',730,615,230)]:
        a1,a2 = sample(a,x1,y),sample(a,x2,y)
        out[row] = dict(deep=a1,pearl=a2,gap=round(a2['luma']-a1['luma'],2))
    return out


def verify(frames):
    if len(frames)!=5:
        raise ValueError("Need five frames")
    for name,rows in frames.items():
        for key in ("near","far"):
            s=rows[key]
            r,g,b=s["deep"]["median"]
            if not 10 <= s["gap"] <= 52 or r-g > 66:
                raise ValueError(f"Insufficient grid visibility or excessive tile contrast: {name} {key} {s}")
            if not 48 <= s["deep"]["luma"] < s["pearl"]["luma"] <= 142:
                raise ValueError(f"Lost dark or bright silhouettes: {name} {key} {s}")
            if any(s[k]["spread"]>25 for k in ("deep","pearl")):
                raise ValueError(f"Occupied patch or visual noise: {name} {key}")


def collect(root):
    data={}
    for i in range(1,6):
        name=f"Shared_Combat_Hit_Crit_{i:02}.png"
        data[name]=board(root/"Shared"/name)
    return data


if __name__=='__main__':
    cli=ArgumentParser()
    cli.add_argument('root',type=Path)
    cli.add_argument('--strict',action='store_true')
    cli.add_argument('--out',type=Path)
    args=cli.parse_args()
    frames=collect(args.root)
    print(next(iter(frames.values())))
    if args.out:
        args.out.write_text(json.dumps(frames,indent=2)+"\n",encoding='utf8')
    if args.strict:
        verify(frames)

