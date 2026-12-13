"""Fail packaging if packaging/release/game.toml drifts from game.toml.

The player copy must equal the project game.toml except for the [game] `disc`
line (a developer-only path). Comments and blank lines are ignored."""
import re
import sys
from pathlib import Path


def meaningful(path, drop_disc):
    rows = []
    for line in Path(path).read_text(encoding='utf-8').splitlines():
        text = line.strip()
        if not text or text.startswith('#'):
            continue
        if drop_disc and re.match(r'^disc\s*=', text):
            continue
        rows.append(text)
    return rows


def main():
    root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path('.')
    dev = meaningful(root / 'game.toml', drop_disc=True)
    player = meaningful(root / 'packaging' / 'release' / 'game.toml', drop_disc=False)
    if any(re.match(r'^disc\s*=', row) for row in player):
        print('packaging/release/game.toml must not contain a [game] disc path')
        return 1
    if dev != player:
        print('packaging/release/game.toml differs from game.toml (beyond the disc line):')
        for row in sorted(set(dev) ^ set(player)):
            side = 'game.toml only' if row in dev else 'player copy only'
            print('  [%s] %s' % (side, row))
        return 1
    print('player game.toml matches game.toml (minus the developer disc path)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
