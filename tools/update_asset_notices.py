#!/usr/bin/env python3
"""Rebuild packaging/release/asset-notices.json from the art and fonts on disk.

The release packager (psxrecomp/tools/release/psx_notices.py) refuses to ship
an image or font whose SHA-256 has no reviewed notice. Every time Smashing's
own art changes, its hash changes, so this file has to follow. Run it after
replacing any file below:

    python tools/update_asset_notices.py          # rewrite the catalogue
    python tools/update_asset_notices.py --check  # exit 1 if it is out of date

Each rule says which notice covers which files. A launcher image or font that
no rule covers is an error, so new art cannot ship without a notice.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import sys
from fnmatch import fnmatch
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CATALOGUE = ROOT / 'packaging/release/asset-notices.json'
NOTICES = ROOT / 'packaging/release/notices'

# (files, component, upstream, notice) -- files are globs relative to ROOT.
RULES = [
    (['launcher/assets/img/brand_game.tga', 'launcher/assets/img/logo.png'],
     'Smashing logo (launcher mark)', 'Smashing project: art/wordmark_master.png, art/quiver/smashing_logo_transparent.png',
     'SMASHING-LOGO-NOTICE.txt'),
    (['launcher/assets/img/boxart.tga'],
     'Smashing cover art (launcher box art)', 'Smashing project: art/icon_master_1024.png',
     'SMASHING-COVER-NOTICE.txt'),
    (['icon/psxrecomp.png', 'icon/psxrecomp.ico', 'launcher/assets/img/icon.png'],
     'Smashing app icon (window, taskbar and launcher)', 'Smashing project: art/icon_master_1024.png',
     'SMASHING-ICON-NOTICE.txt'),
    (['launcher/assets/img/scene.jpg'],
     'Smashing launcher scene', 'Smashing project: art/smashing_background_master.jpg',
     'SMASHING-SCENE-NOTICE.txt'),
    (['launcher/assets/img/map.jpg'],
     'Smashing expedition map', 'Smashing project: art/map_master.png',
     'SMASHING-MAP-NOTICE.txt'),
    (['launcher/assets/img/frame.png'],
     'Smashing picture frame', 'Smashing project: art/frame_master.png, art/frame_slim_master.png',
     'SMASHING-FRAME-NOTICE.txt'),
    (['launcher/assets/img/pad_*.tga', 'launcher/assets/img/memcard.tga'],
     'Smashing controller and memory card pictures',
     'Smashing project: art/controller_master.png, art/memcard_master.png',
     'SMASHING-HARDWARE-ART-NOTICE.txt'),
    (['launcher/assets/fonts/LilitaOne-*.ttf'],
     'Lilita One (font)', 'https://fonts.google.com/specimen/Lilita+One', 'LILITA-ONE-OFL.txt'),
    (['launcher/assets/fonts/Caveat-*.ttf'],
     'Caveat (font)', 'https://fonts.google.com/specimen/Caveat', 'CAVEAT-OFL.txt'),
]

# What the packager looks at (psx_notices.collect_assets).
ASSET_SUFFIXES = ('.ttf', '.otf', '.png', '.tga', '.jpg', '.jpeg', '.ico', '.webp', '.bmp', '.svg')


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def build() -> dict:
    catalogue: dict = {}
    covered: set[Path] = set()
    for globs, component, upstream, notice in RULES:
        notice_path = NOTICES / notice
        if not notice_path.is_file():
            raise SystemExit(f'missing notice: {notice_path.relative_to(ROOT)}')
        entry = {'component': component, 'upstream': upstream,
                 'notices': [{'file': f'notices/{notice}', 'sha256': sha256(notice_path)}]}
        for pattern in globs:
            for path in sorted(ROOT.glob(pattern)):
                if path.is_file():
                    covered.add(path)
                    catalogue[sha256(path)] = entry
    stray = [p for p in sorted((ROOT / 'launcher').rglob('*'))
             if p.is_file() and p.suffix.lower() in ASSET_SUFFIXES and p not in covered]
    if stray:
        names = '\n  '.join(str(p.relative_to(ROOT)) for p in stray)
        raise SystemExit('no notice rule covers:\n  ' + names +
                         '\nadd a rule in tools/update_asset_notices.py (and a notice text).')
    return catalogue


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--check', action='store_true', help='only report whether the file is current')
    args = parser.parse_args()
    text = json.dumps(build(), indent=2) + '\n'
    current = CATALOGUE.read_text(encoding='utf-8') if CATALOGUE.is_file() else ''
    if args.check:
        if current != text:
            print('asset-notices.json is out of date: run python tools/update_asset_notices.py')
            return 1
        print('asset-notices.json is current.')
        return 0
    if current == text:
        print('asset-notices.json already current.')
    else:
        CATALOGUE.write_text(text, encoding='utf-8', newline='\n')
        print(f'wrote {CATALOGUE.relative_to(ROOT)} ({len(json.loads(text))} files)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
