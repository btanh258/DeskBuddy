"""Measure an unsigned HUD size probe with the actual OTA verification code linked."""
import argparse
from pathlib import Path
import re

from firmware_package import MAX_IMAGE_SIZE, TRAILER_SIZE, validate_image, version_parts

ROOT = Path(__file__).resolve().parents[1]


def check(image):
    header = (ROOT / "include/ota_public_key.local.h").read_text(encoding="ascii")
    pem = re.search(r"-----BEGIN PUBLIC KEY-----.*?-----END PUBLIC KEY-----", header, re.S)
    if not pem or pem[0].encode("ascii") not in image:
        raise ValueError("Expected the CYD OTA public key in the test image")
    version = re.search(r'DESKBUDDY_VERSION "([^"]+)"', (ROOT / "include/version.h").read_text())[1]
    for marker in (b"Firmware signature invalid", b"https://api.github.com/repos/", b"HUD_DeskBuddy"):
        if marker not in image:
            raise ValueError(f"Missing feature marker {marker!r}")
    total = len(image) + TRAILER_SIZE
    print(f"Image {len(image)}, OTA trailer {TRAILER_SIZE}, total {total}, free {MAX_IMAGE_SIZE-total} bytes")
    validate_image(image, version_parts(version))
    if total > MAX_IMAGE_SIZE:
        raise ValueError("The signed OTA package would exceed one CYD application slot")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("probe", type=Path)
    check(cli.parse_args().probe.read_bytes())
