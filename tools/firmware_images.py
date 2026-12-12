"""Makes the two firmware files the web flasher and the release use.

Run after `pio run -e esp32dev`, from the project folder:

    pip install "esptool>=4.7,<5"
    python tools/firmware_images.py --out dist --name battery-monitor-v1.0

It writes:

  <name>-factory.bin  bootloader, partition table, boot data and firmware
                      merged into one image, flashed at 0x0. This is a first
                      install: it also clears the settings and calibration.
  <name>-update.bin   the firmware alone, flashed at 0x10000. The settings,
                      calibration and logs are left as they are.
"""
import argparse
import shutil
import subprocess
import sys
from pathlib import Path

BUILD = Path(".pio/build/esp32dev")
FRAMEWORK = Path.home() / ".platformio/packages/framework-arduinoespressif32"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", default="dist", help="output folder (default dist)")
    ap.add_argument("--name", default="battery-monitor", help="file name prefix")
    args = ap.parse_args()

    boot_app0 = FRAMEWORK / "tools/partitions/boot_app0.bin"
    parts = {
        "0x1000": BUILD / "bootloader.bin",
        "0x8000": BUILD / "partitions.bin",
        "0xe000": boot_app0,
        "0x10000": BUILD / "firmware.bin",
    }
    missing = [str(p) for p in parts.values() if not p.exists()]
    if missing:
        sys.exit("Missing (build esp32dev first?): " + ", ".join(missing))

    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    factory = out / f"{args.name}-factory.bin"
    update = out / f"{args.name}-update.bin"

    cmd = [sys.executable, "-m", "esptool", "--chip", "esp32", "merge_bin", "-o", str(factory),
           "--flash_mode", "keep", "--flash_freq", "keep", "--flash_size", "keep"]
    for offset, path in parts.items():
        cmd += [offset, str(path)]
    subprocess.run(cmd, check=True)
    shutil.copyfile(parts["0x10000"], update)
    check(factory, update)

    for f in (factory, update):
        print(f"{f}  {f.stat().st_size:,} bytes")


def check(factory, update):
    """Stops with an error if either file isn't laid out as the flasher expects."""
    img, app = factory.read_bytes(), update.read_bytes()
    problems = []
    if img[0x1000] != 0xE9:
        problems.append("no bootloader image at 0x1000")
    if img[0x8000:0x8002] != b"\xaa\x50":
        problems.append("no partition table at 0x8000")
    if app[0] != 0xE9:
        problems.append("update file isn't an ESP32 app image")
    if img[0x10000:0x10000 + len(app)] != app:
        problems.append("the factory image's firmware differs from the update file")
    if problems:
        sys.exit("Firmware files are wrong: " + "; ".join(problems))
    # esptool checks the app image's checksum and hash
    subprocess.run([sys.executable, "-m", "esptool", "--chip", "esp32", "image_info", str(update)],
                   check=True, stdout=subprocess.DEVNULL)
    print("Checked: bootloader, partition table and firmware are where the flasher expects them")


if __name__ == "__main__":
    main()
