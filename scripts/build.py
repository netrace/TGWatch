"""Compile with Arduino CLI already installed and available on PATH."""
import argparse
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
INDEX = 'https://espressif.github.io/arduino-esp32/package_esp32_index.json'
FQBN = 'esp32:esp32:esp32c6:CDCOnBoot=cdc,FlashSize=4M,PartitionScheme=huge_app,FlashMode=qio,FlashFreq=80'
LIBRARIES = ['ArduinoJson@7.4.2', 'WebSockets@2.7.1',
             'Adafruit ST7735 and ST7789 Library@1.11.0',
             'Adafruit GFX Library@1.12.6', 'Adafruit BusIO@1.17.4']

def run(*args):
    subprocess.run(['arduino-cli', *args], check=True)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--setup', action='store_true', help='Install pinned core and libraries first')
    args = parser.parse_args()
    if args.setup:
        run('core', 'update-index', '--additional-urls', INDEX)
        run('core', 'install', 'esp32:esp32@3.3.1', '--additional-urls', INDEX)
        for library in LIBRARIES:
            run('lib', 'install', library)
    run('compile', '--fqbn', FQBN, '--output-dir', str(ROOT / 'build'), str(ROOT / 'TGWatch'))

if __name__ == '__main__':
    main()
