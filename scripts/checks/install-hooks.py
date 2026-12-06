#!/usr/bin/env python3
"""Enable tracked hooks in this clone without changing global Git settings."""
import argparse
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--ncs-root', required=True)
parser.add_argument('--toolchain-root', help='Nordic desktop toolchain containing environment.json')
args = parser.parse_args()

def git(*args):
    return subprocess.run(['git', *args], cwd=ROOT, text=True, capture_output=True, check=True)

old = subprocess.run(['git', 'config', '--get', 'core.hooksPath'], cwd=ROOT,
                     capture_output=True, text=True).stdout.strip()
if old and old != '.githooks':
    raise SystemExit(f'Existing hooksPath {old!r}: integrate it before enabling these hooks.')
ncs = Path(args.ncs_root).expanduser().resolve()
if not (ncs / 'zephyr/scripts/twister').is_file():
    raise SystemExit('NCS root must contain zephyr/scripts/twister.')
if args.toolchain_root:
    toolchain = Path(args.toolchain_root).expanduser().resolve()
    if not (toolchain / 'environment.json').is_file():
        raise SystemExit('Toolchain root must contain environment.json.')
    git('config', '--local', 'dryspool.toolchainRoot', str(toolchain))
node = shutil.which('node')
if not node:
    raise SystemExit('Install Node 24 and make node available before enabling the hook.')
git('config', '--local', 'dryspool.node', node)
git('config', '--local', 'dryspool.ncsRoot', str(ncs))
git('config', '--local', 'core.hooksPath', '.githooks')
print('Enabled .githooks in this clone. Run python3 scripts/checks/check.py all to verify prerequisites.')
