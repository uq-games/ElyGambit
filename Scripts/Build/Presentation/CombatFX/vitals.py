"""Read final Slate pixels from a fixed, instrumented 1080p PIE formation."""
import argparse
from pathlib import Path
import json
import numpy as np
from PIL import Image
from hashlib import sha256
import statistics


def ranges(row):
    on = np.flatnonzero(np.diff(np.r_[0, row, 0]))
    return list(zip(on[::2], on[1::2]))


def measure(img, x, y, ally):
    # x is the true projection of the head. Find the life fill from that
    # point, before looking for glyphs in the dark badge on its left.
    r, g, b = img[y-31:y+16, x-75:x+82].astype(int).transpose(2, 0, 1)
    tint = ((g > 140) & (g > r * 1.17) & (b > 85) & (g > b * .94) if ally
            else (r > 128) & (g < 105) & (b < 94) & (r > 1.7*g))
    rows = []
    for j, line in enumerate(tint):
        spans = [(i,k) for i,k in ranges(line) if i < 75 < k and k-i >= 37]
        if spans:
            a,z = spans[0]
            rows.append((j,int(a),int(z)))
    if not rows:
        raise ValueError(f"Missing life fill at {x}, {y}")
    runs = ranges([any(a==j for a,_,_ in rows) for j in range(tint.shape[0])])
    first, end = max(runs, key=lambda s:s[1]-s[0])
    spans = [(j,a,z) for j,a,z in rows if first <= j < end]
    left = int(statistics.median(a for j,a,z in spans)) + x-75
    height = int(end-first)
    width = float(statistics.median(z-a for j,a,z in spans))
    top = y-31+int(first)
    # The right tip of the diamond touches the bar. Estimate its centre
    # from the projected layout, leaving a small inset for antialiasing.
    cx = left - (9 if height<7 else 17)
    cy = top+height//2+4
    rx,ry = (6,7) if height<7 else (12,13)
    region = img[cy-ry:cy+ry,cx-rx:cx+rx,:].astype(int)
    white = (region.min(2)>=173) & (region.max(2)-region.min(2)<37)
    # Use the connected component to exclude bright embroidery at the tips.
    marks = []
    for sy,sx in zip(*np.where(white)):
        if not white[sy,sx]:
            continue
        work = [(sy,sx)]
        white[sy,sx] = False
        pixels = []
        for j,i in work:
            pixels.append((int(j),int(i)))
            for t in range(max(0,j-1),min(2*ry,j+2)):
                for s in range(max(0,i-1),min(2*rx,i+2)):
                    if white[t,s]:
                        work.append((t,s))
                        white[t,s]=False
        a,b = zip(*pixels)
        h = max(a)-min(a)+1
        if h>=5 and min(a)<ry<max(a):
            marks.append((h,len(a),len(a)/h))
    marks.sort(reverse=True)
    return dict(fill_px=height,width_px=width,box=[left,top,cx,cy],
                glyphs=len(marks),cap_height=min((m[0] for m in marks),default=0),
                ink_px=sum(m[1] for m in marks),stroke_px=round(min((m[2] for m in marks),default=0),2))


def split_loss(file):
    with Image.open(file) as im:
        if im.size!=(1920,1080):
            raise ValueError(file)
        r,g,b = np.asarray(im.convert('RGB').crop((368,294,1401,402))).astype(int).transpose(2,0,1)
    def centre(mask):
        y,x = np.nonzero(mask)
        if len(x)<350:
            raise ValueError(f"No legible hit in {file}")
        return dict(x=float(np.median(x))+368,y=float(np.median(y))+294,pixels=len(y))
    return dict(guard=centre((r>128)&(r<207)&(b>207)&(g>194)&(b-r>51)),
                health=centre((r>222)&(b>103)&(b<197)&(g<165)&(g>77)&(r>1.45*g)))

def collect(root):
    out=[]
    key='Shared_Combat_Hit_Crit'
    for i in range(1,6):
        file=root/'Shared'/f'{key}_{i:02d}.png'
        with Image.open(file) as im:
            if im.size!=(1920,1080):
                raise ValueError(file)
            data = np.asarray(im.convert('RGB'))
        out.append(dict(frame=file.name,sha256=sha256(file.read_bytes()).hexdigest(),
                        split=split_loss(root/'Shared'/f'Shared_Combat_Hit_ShieldBreak_{i:02d}.png'),
                        middle=measure(data,960,424,True), far=measure(data,960,189,False),
                        left=measure(data,821,278,False),right=measure(data,1098,278,False)))
    return out


def verify(items):
    if len(items)!=5 or len({s['sha256'] for s in items})!=5:
        raise ValueError("Need five different exposures")
    for ob in items:
        left,right=ob["split"]["guard"]["x"],ob["split"]["health"]["x"]
        if not (805<left<955 and 966<right<1116):
            raise ValueError(f"Absorb or health loss closer to a different unit in {ob['frame']}: {left}, {right}")
        for group,n in [('middle',2),('left',1),('right',1),('far',1)]:
            t=ob[group]
            if t['fill_px']<9 or t['width_px']<79 or t['glyphs']!=n or t['cap_height']<15 or t['stroke_px']<2.5:
                raise ValueError(f"Insufficient gauge clarity at {ob['frame']} {group}: {t}")


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('root',type=Path)
    p.add_argument('--strict',action='store_true')
    p.add_argument('--out',type=Path)
    args=p.parse_args()
    rows=collect(args.root)
    print("pair",[(s["split"]["guard"]["x"],s["split"]["health"]["x"]) for s in rows])
    for key in ('middle','left','right','far'):
        print(key,rows[0][key], min(r[key]['cap_height'] for r in rows))
    if args.out:
        args.out.write_text(json.dumps(rows,indent=2)+'\n',encoding='utf8')
    if args.strict:
        verify(rows)
