"""Flash release binaries after checking their SHA-256; run from any directory."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]

def verify():
    for line in (ROOT / 'SHA256SUMS.txt').read_text().splitlines():
        digest, name = line.split(maxsplit=1)
        path = ROOT / name.strip()
        if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            raise SystemExit(f'Invalid hash: {name}. Download the release again.')

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', help='COM17, /dev/ttyACM0, ...')
    parser.add_argument('--mode', choices=['install', 'update'])
    parser.add_argument('--verify-only', action='store_true')
    args = parser.parse_args()
    verify()
    print('SHA-256 checks passed.')
    if args.verify_only:
        return
    if not args.port or not args.mode:
        parser.error('--port and --mode are required to flash the board')
    full = args.mode == 'install'
    name = 'TGWatch-esp32c6-full.bin' if full else 'firmware.bin'
    print('Full installation: configuration will be cleared.' if full else
          'Application only: requires existing TGWatch partitions.')
    subprocess.run([sys.executable, '-m', 'esptool', '--chip', 'esp32c6',
                    '--port', args.port, '--baud', '460800', 'write-flash',
                    '0x0' if full else '0x10000', str(ROOT / 'firmware' / name)], check=True)

if __name__ == '__main__':
    main()
