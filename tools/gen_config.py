#!/usr/bin/env python3
"""Update the local config.h with credentials from a TinyTuya devices.json."""

import argparse
import getpass
import ipaddress
import json
from pathlib import Path
import re
import sys
from tempfile import NamedTemporaryFile

INCLUDE = Path(__file__).resolve().parents[1] / "include"
DEVICES = {
    "Light Bedroom": "TUYA_BULB",
    "Switch Terrarium": "TUYA_TERRARIUM",
    "Switch Fish Tank": "TUYA_FISHTANK",
    "Plug Sparkx i7": "TUYA_PLUG",
}


def string_define(name):
    return re.compile(rf'^(#define\s+{name}\s+)"(?:\\.|[^"\\])*"', re.MULTILINE)


def set_value(config, name, value):
    # Use octal escapes for control bytes so following digits cannot extend them.
    escaped = "".join(
        "\\" + char if char in ('"', "\\") else
        f"\\{ord(char):03o}" if ord(char) < 32 or ord(char) == 127 else char
        for char in value
    )
    config, count = string_define(name).subn(
        lambda match: f'{match[1]}"{escaped}"', config, count=1
    )
    if not count:
        raise ValueError(f"Missing configuration entry: {name}")
    return config


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("devices_json", type=Path)
    cli.add_argument("--wifi-ssid")
    cli.add_argument("--wifi-pass")
    cli.add_argument("--no-prompt", action="store_true")
    args = cli.parse_args()

    destination = INCLUDE / "config.h"
    template = INCLUDE / "config.h.example"
    temporary = None
    try:
        devices = json.loads(args.devices_json.read_text(encoding="utf-8-sig"))
        if not isinstance(devices, list):
            raise ValueError("devices.json must contain a list of devices")
        config = (destination if destination.exists() else template).read_text(encoding="utf-8-sig")
        updated = set()

        for entry in devices:
            if not isinstance(entry, dict):
                raise ValueError("Each device must be a JSON object")
            name = entry.get("name")
            prefix = DEVICES.get(name.strip()) if isinstance(name, str) else None
            if prefix is None:
                continue
            if prefix in updated:
                raise ValueError(f"Duplicate entry for {prefix}")
            key = entry.get("key")
            if not isinstance(key, str) or len(key.encode("utf-8")) != 16:
                raise ValueError(f"{prefix} requires a 16-byte local key")
            address = entry.get("ip")
            if address:
                try:
                    address = str(ipaddress.IPv4Address(address))
                except (ValueError, TypeError):
                    raise ValueError(f"{prefix} requires an IPv4 address") from None
                config = set_value(config, f"{prefix}_IP", address)
            config = set_value(config, f"{prefix}_KEY", key)
            updated.add(prefix)

        ssid, password = args.wifi_ssid, args.wifi_pass
        if not args.no_prompt and ssid is None and password is None and sys.stdin.isatty():
            ssid = input("Wi-Fi name (Enter to keep current): ") or None
            password = getpass.getpass("Wi-Fi password (Enter to keep current): ") or None
        if ssid is not None:
            config = set_value(config, "WIFI_SSID", ssid)
        if password is not None:
            config = set_value(config, "WIFI_PASS", password)

        with NamedTemporaryFile(mode="w", encoding="utf-8", dir=INCLUDE, delete=False) as output:
            temporary = Path(output.name)
            output.write(config)
        temporary.replace(destination)
    except (OSError, ValueError, EOFError, KeyboardInterrupt) as error:
        print(f"Error: {error}", file=sys.stderr)
        return 1
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)

    print(f"Updated include/config.h for {len(updated)} devices.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
