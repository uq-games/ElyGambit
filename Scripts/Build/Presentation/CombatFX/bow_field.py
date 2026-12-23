"""Bake the deformed ice bow's geometric attributes in its *second* UV chart.

No colour map is baked. Store signed distance, local width fraction and longitudinal
coordinate for the glass caustic shader. The small bow strings share the slot but
not a chart with the limbs. Mirrored vertices reuse identical UVs and z values.
"""
from argparse import ArgumentParser
from hashlib import sha256
import json
from pathlib import Path

import cv2
import numpy as np
from scipy.ndimage import distance_transform_edt

ROOT = Path(__file__).resolve().parents[4]
SOURCE = ROOT / "SourceArt/Weapons/Derived/icebow-source-attributes.json"
OUT = ROOT / "SourceArt/Weapons/Derived/T_EG_TidalField.png"
ORIGIN = "a135048b5098f5aa2249b8500efcc0e39d8aed6cbbde8a543c4596c69ddea955"


def bake(source: Path):
    raw = source.read_bytes()
    if sha256(raw).hexdigest() != ORIGIN:
        raise ValueError("Reconcile UV1 and string section before changing the mesh")
    doc = json.loads(raw)["fields"]
    xyz = np.array(doc["m_Vertices"]).reshape(-1, 3)
    uv = np.array(doc["m_UV1"]).reshape(-1, 2)
    uv[:, 1] = 1 - uv[:, 1]
    triangles = np.array(doc["m_Indices"]).reshape(-1, 3)
    size = 2048
    pos = np.rint(uv * (size - 1)).astype(np.int32)
    region = np.zeros((size, size), np.uint8)
    along = np.zeros_like(region, np.float32)
    z = xyz[:, 2]
    normalized = (z-z.min()) / np.ptp(z)
    for face in triangles[:7032//3]:
        # Interpolate the longitudinal coordinate on each triangle in bind pose.
        p = pos[face]
        x, y, w, h = cv2.boundingRect(p)
        a = np.column_stack([p, np.ones(3)])
        if abs(np.linalg.det(a)) < .1:
            continue
        ax, ay, d = np.linalg.solve(a, normalized[face])
        mask = np.zeros((h, w), np.uint8)
        cv2.fillConvexPoly(mask, p - (x, y), 1)
        j, i = np.nonzero(mask)
        i += x
        j += y
        region[j, i] = 1
        along[j, i] = ax*i + ay*j + d
    inside = distance_transform_edt(region)
    outside, near = distance_transform_edt(1-region, return_indices=True)
    # The second chart lays the limbs vertically. Work per span to avoid bridging gaps.
    span = np.zeros_like(along)
    for row, line in enumerate(region):
        edges = np.flatnonzero(np.diff(np.pad(line, 1)))
        for first, last in edges.reshape(-1, 2):
            span[row, first:last] = (np.arange(last-first) + .5)/(last-first)
    coord = tuple(near)
    data = np.stack([along[coord], span[coord], .5 + (inside-outside)/160], axis=-1)
    # String islands have no limb thickness. Flag them with an unambiguous negative SDF.
    strings = np.zeros_like(region)
    for face in triangles[7032//3:]:
        cv2.fillConvexPoly(strings, pos[face], 1)
    data[(cv2.dilate(strings, np.ones((9, 9), np.uint8)) != 0) & (region == 0)] = (.5, .5, 0.)
    small = cv2.resize(data, (512, 512), interpolation=cv2.INTER_AREA)
    return np.rint(np.clip(small, 0., 1.) * 255).astype(np.uint8)


if __name__ == "__main__":
    parser = ArgumentParser()
    parser.add_argument("--source", type=Path, default=SOURCE)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    result = bake(args.source)
    if args.check:
        if not np.array_equal(result, cv2.imread(str(OUT))):
            raise ValueError("TidalField differs from UV1")
    elif not cv2.imwrite(str(OUT), result):
        raise IOError(OUT)
    print(OUT, sha256(OUT.read_bytes()).hexdigest())
