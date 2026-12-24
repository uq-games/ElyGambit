"""Build a paired, keyless demo kit in a new directory. Never touch the release issuer."""
from __future__ import annotations

import argparse
from pathlib import Path

from cryptography.hazmat.primitives.asymmetric import ed25519

import livepatch as lp


def prepare(image: Path, output: Path, cycles: int = 256) -> None:
    if not 1 <= cycles <= 2048:
        raise ValueError("expected 1..2048 sets of offers")
    with image.open("rb") as stream:
        png = stream.read(lp.IMAGE_LIMIT + 1)
    lp.artwork(png)
    output.mkdir(parents=True, exist_ok=False)
    key = ed25519.Ed25519PrivateKey.generate()
    # Every number is unique. Restoring the courtyard is always a *new* release.
    # The offline signing key is never serialized, even in the publisher package.
    profiles = ((8, png), (6, png), (6, None))
    records = []
    for revision in range(1, cycles * len(profiles) + 1):
        gold, picture = profiles[(revision - 1) % len(profiles)]
        records.append(lp.sign(key, revision, gold, picture))
    lp.save(output / "Preview/manifest.pub", lp.public_key(key).encode("ascii"))
    lp.save(output / "Preview/base.json", lp.sign(key, 0, None))
    lp.save(output / "Starfall/offers.jsonl", b"\n".join(records) + b"\n")
    lp.save(output / "Starfall/Starfall.png", png)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("image", type=Path)
    cli.add_argument("output", type=Path)
    cli.add_argument("--cycles", type=int, default=256)
    args = cli.parse_args()
    prepare(args.image, args.output, args.cycles)
