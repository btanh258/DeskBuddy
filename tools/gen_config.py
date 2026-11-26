#!/usr/bin/env python3
"""Generate include/config.h from TinyTuya devices.json (LOCAL ONLY).

Usage (on your own PC, in the repo root):
    python tools/gen_config.py devices.json

Reads the TinyTuya dump (device IPs + local keys) and fills the
placeholders in include/config.h.example, writing include/config.h.
That file is gitignored — never commit it, and never share devices.json
(it contains your Tuya local keys).
"""
import json, sys, pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
NAMES = {
    "Light Bedroom": ("TUYA_BULB", "bulb"),
    "Switch Terrarium": ("TUYA_TERRARIUM", "switch"),
    "Switch Fish Tank": ("TUYA_FISHTANK", "switch"),
    "Plug Sparkx i7": ("TUYA_PLUG", "plug"),
}

def main():
    if len(sys.argv) != 2:
        print("usage: python tools/gen_config.py devices.json")
        return 1
    devices = json.loads(pathlib.Path(sys.argv[1]).read_text())
    tmpl = (ROOT / "include" / "config.h.example").read_text()
    out = tmpl
    for d in devices:
        name = d.get("name", "").strip()
        if name in NAMES:
            print(f"{name}: ip={d.get('ip')} key={'*' * len(d.get('key') or '')}")
        else:
            print(f"skip unknown device: {name!r}")
    # Line-based replacement (robust to the placeholder IP above)
    lines = []
    by_prefix = {}
    for d in devices:
        name = d.get("name", "").strip()
        if name in NAMES and d.get("ip") and d.get("key"):
            by_prefix[NAMES[name][0]] = (d["ip"], d["key"])
    for line in out.splitlines():
        done = False
        for prefix, (ip, key) in by_prefix.items():
            if line.startswith(f"#define {prefix}_IP "):
                lines.append(f'#define {prefix}_IP "{ip}"'); done = True; break
            if line.startswith(f"#define {prefix}_KEY "):
                lines.append(f'#define {prefix}_KEY "{key}"'); done = True; break
        if not done:
            lines.append(line)
    dest = ROOT / "include" / "config.h"
    dest.write_text("\n".join(lines) + "\n")
    print(f"wrote {dest} — check it, then DO NOT commit it.")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
