"""Prepare the first managed copy, retaining the user's original installation."""
import argparse
from pathlib import Path
from updater import Client

if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('root', type=Path)
    p.add_argument('release', type=Path)
    p.add_argument('--serial', type=int, default=1)
    a = p.parse_args()
    publisher = a.root/'publisher'
    client = Client(a.root/'Player'/'Install', (publisher/'public.bin').read_bytes())
    client.bootstrap(a.release, (publisher/f'build-{a.serial}.json').read_bytes())
    print(client.installed()[1]['version'])
