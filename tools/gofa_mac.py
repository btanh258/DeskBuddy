"""Estimate the public Bluetooth MAC for the classic DeskBuddy CYD ESP32.
Reading the default eFuse MAC resets the board but does not write flash.
Always verify against the BLE advertisement before registration.
"""
import argparse
from pathlib import Path
import re
import subprocess


def expected_mac(output):
    found = re.search(r"(?im)^\s*MAC:\s*((?:[0-9a-f]{2}:){5}[0-9a-f]{2})\b", output)
    if not found:
        raise ValueError("Cannot find the factory MAC in esptool output.")
    base = bytearray.fromhex(found.group(1).replace(":", ""))
    if base[5] > 253 or base[0] & 1 or not any(base):
        raise ValueError("Unexpected base MAC. Check the address via BLE.")
    # ESP32 with CONFIG_ESP_MAC_UNIVERSAL_MAC_ADDRESSES_FOUR.
    base[5] += 2
    return base.hex(":").upper()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", help="USB serial port, e.g. COM7")
    args = parser.parse_args()
    if not re.fullmatch(r"COM[1-9][0-9]*", args.port, re.I):
        parser.error("Specify the DeskBuddy USB serial COM port.")
    tool = Path.home() / ".platformio/packages/tool-esptool/esptool.exe"
    if not tool.exists():
        parser.error("PlatformIO esptool is missing.")
    result = subprocess.run(
        [str(tool), "--chip", "esp32", "--port", args.port, "--no-stub", "read-mac"],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=40,
    )
    if result.returncode:
        parser.error(result.stdout)
    try:
        print("Expected Bluetooth MAC:", expected_mac(result.stdout))
    except ValueError as exc:
        parser.error(str(exc))
    print("For classic ESP32 with 4 default MACs only. Verify via BLE before registration.")
