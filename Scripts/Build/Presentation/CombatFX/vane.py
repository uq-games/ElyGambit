"""Measure limb coverage on the locked Ocean review camera. Counts are display RGB,
not an estimate of physical opacity. The right window also contains a second actor.
"""
from argparse import ArgumentParser
import json
from pathlib import Path

import cv2
import numpy as np
from PIL import Image

WINDOWS = ((735,353,848,454), (1083,418,1187,592))
NAMES = tuple(f'Ocean_Human_{stem}_{i:02d}' for stem, n in (("Bow",5), ("Arrow",2)) for i in range(1,n+1))


def samples(frame):
    if frame.shape != (1080, 1920, 3):
        raise ValueError("Requires native 1080p PIE")
    out = []
    for x,y,end,bottom in WINDOWS:
        block = frame[y:bottom,x:end].astype(np.int16)
        r, _, b = block.transpose(2,0,1)
        pale = (block.min(2) > 159).astype(np.uint8)
        _, _, regions, _ = cv2.connectedComponentsWithStats(pale)
        out.append(dict(pale=int(pale.sum()), blue=int((b>155).sum()), cool=int(((b-r>42)&(b>128)).sum()),
                        largest=int(regions[1:,-1].max(initial=0))))
    return out


def read(folder):
    out = {}
    for name in NAMES:
        with Image.open(folder/"Ocean"/(name+".png")) as frame:
            out[name] = samples(np.asarray(frame.convert("RGB")))
    return out


def check(doc):
    if set(doc) != set(NAMES):
        raise ValueError("Need draw, release and departure")
    for name, (left, right) in doc.items():
        if left["cool"] < 350 or left["blue"] < 580 or right["cool"] < 1450:
            raise ValueError("Missing glass, colour or opposite wing "+name)
        if left["pale"] > 1050 or left["largest"] > 565 or right["pale"] > 2850:
            raise ValueError("Opaque or overbright limb "+name)


if __name__ == "__main__":
    cli = ArgumentParser()
    cli.add_argument('root',type=Path)
    cli.add_argument('--strict',action='store_true')
    args = cli.parse_args()
    data = read(args.root)
    for index in (0, 1):
        for key in ("pale","blue","cool","largest"):
            raw=[pair[index][key] for pair in data.values()]
            print(index,key,min(raw),round(float(np.mean(raw)),1),max(raw))
    (args.root/'BowWindows.json').write_text(json.dumps(data,indent=2)+'\n', encoding='utf8')
    if args.strict:
        check(data)
