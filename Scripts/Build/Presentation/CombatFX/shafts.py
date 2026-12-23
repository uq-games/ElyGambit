"""Rendered orientation vs. local motion in fixed 1080p shots. Work in screen space."""
import argparse
import json
from pathlib import Path
import cv2
from PIL import Image
import numpy as np

CASES = {
    "Shared_Combat_Projectile": "ice",
    "Shared_Monster_Eye_Blast": "metal",
    "Prism_Elysia_Projectile": "rose",
    "Prism_VillV_Burst": "metal",
    "Prism_Aponia_Projectile": "metal",
    "Ocean_Human_Bow": "moon",
    "Ocean_Human_Arrow": "moon",
    "Canvas_Griseo_Projectile": "ice",
    "Canvas_Eden_Projectile": "metal",
    "Enrage_Corruption_Basic": "boss",
    "Abyss_Corruption_Basic": "boss",
    "Mirror_Corruption_Basic": "boss",
}

def mask(key, rgb):
    r,g,b = rgb.astype(np.int16).transpose(2,0,1)
    if key == "boss":
        return (r>210)&(r-g>102)&(b>95)&(b-g>70)
    if key == "ice":
        return (b>215)&(g>159)&(b-r>4)
    if key == "metal":
        return (r>224)&(g>160)&(r-b>4)
    if key == "rose":
        return (r>235)&(b>160)&(r-g>12)
    if key == "moon":
        return (b>223)&(g>186)&(b-r>4)&(r>125)
    raise ValueError(key)

def sample(path,key,at,delta):
    x,y = np.rint(at).astype(int)
    with Image.open(path) as im:
        if im.size != (1920,1080):
            raise ValueError(path)
        data = np.array(im.crop((x-85,y-85,x+85,y+85)).convert("RGB"))
    found = mask(key,data).astype(np.uint8)
    n,labels,stats,_ = cv2.connectedComponentsWithStats(cv2.morphologyEx(found,cv2.MORPH_CLOSE,np.ones((3,3),np.uint8)))
    weights = []
    for i in range(1,n):
        if stats[i,-1] < 20: continue
        pts = np.argwhere((labels==i)&(found>0))[:,::-1]-85
        if not len(pts): continue
        distance = np.linalg.norm(pts,axis=1).min()
        if distance<16:
            weights.append((len(pts)/(1.+distance*.15),pts))
    if not weights: return None
    pts=max(weights,key=lambda item:item[0])[1]
    speed = np.linalg.norm(delta)
    forward = delta / max(speed,.001)
    values,axes = np.linalg.eigh(np.cov(pts.T))
    agreement = abs(axes[:,1] @ forward)
    ranges = pts @ forward
    mid = .5*(ranges.max()+ranges.min())
    bias = (ranges.mean()-mid)/max(ranges.max()-ranges.min(),.1)
    return dict(area=len(pts),stretch=round(float(np.sqrt(values[1]/max(.1,values[0]))),2),
                error=round(float(np.degrees(np.arccos(min(1.,agreement)))),2),
                tip=round(float(bias),3),length=round(float(np.ptp(ranges)),2))

def verify(results):
    for name, palette in CASES.items():
        rows=results.get(name,[])
        if len(rows)!=5:
            raise ValueError(f"Missing five native observations for {name}")
        stable=[r for r in rows if r and r["length"]>=20 and r["stretch"]>=1.7]
        if len(stable)<3 or np.median([r["error"] for r in stable])>15:
            raise ValueError(f"Unclear flight axis for {name}: {rows}")
        if palette=="boss" and np.median([r["tip"] for r in stable])<=.01:
            raise ValueError(f"Barb is trailing the shaft in {name}")

def collect(folder,strict=False):
    result={}
    for name,palette in CASES.items():
        scene = folder/name.split('_')[0]
        path=scene/'Details/exposures.json'
        if not path.exists(): continue
        doc=json.loads(path.read_text('utf8'))
        if name not in doc:continue
        frames=list(doc[name]['samples'].values())
        positions=np.array([(s['x'],s['y']) for s in frames])
        if len(frames)!=5 or min(positions.flatten())<0: raise ValueError(name)
        rows=[sample(scene/s['file'],palette,at,delta) for s,at,delta in zip(frames,positions,np.gradient(positions,axis=0))]
        result[name]=rows
        print(name, ' '.join('missing' if not x else f"{x['error']:g}/{x['tip']:g}/{x['length']:g}" for x in rows))
    (folder/'Shafts.json').write_text(json.dumps(result,indent=2)+'\n','utf8')
    if strict:
        verify(result)
    return result

if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('folder',type=Path)
    ap.add_argument('--strict',action='store_true')
    args=ap.parse_args()
    collect(args.folder,args.strict)

