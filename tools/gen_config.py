#!/usr/bin/env python3
"""Generate include/config.h from TinyTuya devices.json (LOCAL ONLY).

Usage (on your own PC, in the repo root):
    python tools/gen_config.py devices.json [--wifi-ssid NAME] [--wifi-pass PASS] [--no-prompt]

Reads the TinyTuya dump (device IPs + local keys) and fills the
placeholders in include/config.h.example, writing include/config.h.
That file is gitignored — never commit it, and never share devices.json
(it contains your Tuya local keys).

WiFi: if you run it in a terminal it asks for your WiFi name + password
so you don't have to edit config.h afterwards. Press Enter to keep the
current value (from an existing config.h, if any). The password is typed
blind (getpass) and never printed. Use --no-prompt (e.g. in scripts) to
skip the questions, or pass --wifi-ssid / --wifi-pass directly.
"""
import argparse, getpass, json, re, sys, pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
NAMES = {
    "Light Bedroom": ("TUYA_BULB", "bulb"),
    "Switch Terrarium": ("TUYA_TERRARIUM", "switch"),
    "Switch Fish Tank": ("TUYA_FISHTANK", "switch"),
    "Plug Sparkx i7": ("TUYA_PLUG", "plug"),
}
PLACEHOLDER_SSID = "YOUR_WIFI_SSID"
PLACEHOLDER_PASS = "YOUR_WIFI_PASSWORD"

def read_define(path, name):
    """Return the value of #define NAME "..." in a config file, or None."""
    try:
        m = re.search(rf'#define {name} "([^"]*)"', path.read_text())
        return m.group(1) if m else None
    except OSError:
        return None

def ask_wifi(cur_ssid, cur_pass):
    """Interactive WiFi prompt. Empty answer keeps the current value."""
    def show(v, placeholder):
        return "(not set)" if v in (None, placeholder) else v
    try:
        ssid = input(f"WiFi name [{show(cur_ssid, PLACEHOLDER_SSID)}]: ").strip()
        if ssid:
            cur_ssid = ssid
        pw = getpass.getpass("WiFi password (Enter = keep current, typed blind): ")
        if pw:
            cur_pass = pw
    except (EOFError, KeyboardInterrupt):
        print("\nWiFi prompt skipped — keeping current values.")
    return cur_ssid, cur_pass

def c_escape(s):
    """Escape a value for a C string literal (config.h). A WiFi password
    containing a quote or backslash would otherwise break the generated
    #define and fail the build with a confusing error."""
    return s.replace("\\", "\\\\").replace('"', '\\"')

def main():
    ap = argparse.ArgumentParser(description="Generate include/config.h from devices.json")
    ap.add_argument("devices_json")
    ap.add_argument("--wifi-ssid", default=None)
    ap.add_argument("--wifi-pass", default=None)
    ap.add_argument("--no-prompt", action="store_true",
                    help="don't ask for WiFi (keeps current values)")
    args = ap.parse_args()

    devices = json.loads(pathlib.Path(args.devices_json).read_text())
    if not isinstance(devices, list):
        print(f"ERROR: {args.devices_json} is not a JSON list of devices "
              f"(got {type(devices).__name__}) — TinyTuya devices.json is a list.")
        return 1
    tmpl = (ROOT / "include" / "config.h.example").read_text()
    dest = ROOT / "include" / "config.h"

    # Current WiFi values: an existing config.h wins (re-running the tool
    # must not wipe a SSID/password you already entered), else the template.
    ssid = read_define(dest, "WIFI_SSID") or PLACEHOLDER_SSID
    passwd = read_define(dest, "WIFI_PASS") or PLACEHOLDER_PASS
    if args.wifi_ssid:
        ssid = args.wifi_ssid
    if args.wifi_pass:
        passwd = args.wifi_pass
    if not args.no_prompt and not args.wifi_ssid and not args.wifi_pass \
            and sys.stdin.isatty():
        ssid, passwd = ask_wifi(ssid, passwd)
    # IPs already in the template (your LAN, e.g. 192.168.1.20 for the plug)
    # are the fallback when TinyTuya did not discover a device on the LAN
    # and left its "ip" field empty — the key still comes from the cloud.
    tmpl_ip = {}
    for line in tmpl.splitlines():
        for prefix in {p for p, _ in NAMES.values()}:
            if line.startswith(f"#define {prefix}_IP "):
                tmpl_ip[prefix] = line.split('"')[1]
    for d in devices:
        name = d.get("name", "").strip()
        if name in NAMES:
            print(f"{name}: ip={d.get('ip') or '(empty — using template IP)'} "
                  f"key={'*' * len(d.get('key') or '')}")
        else:
            print(f"skip unknown device: {name!r}")
    # Line-based replacement (robust to the placeholder IP above)
    lines = []
    by_prefix = {}
    for d in devices:
        name = d.get("name", "").strip()
        if name not in NAMES:
            continue
        prefix = NAMES[name][0]
        key = d.get("key")
        ip = d.get("ip") or tmpl_ip.get(prefix)
        if not key:
            print(f"WARNING: {name}: no local key in devices.json — left as placeholder")
            continue
        if not ip:
            print(f"WARNING: {name}: no IP in devices.json and none in template — left as placeholder")
            continue
        if not d.get("ip"):
            print(f"NOTE: {name}: IP missing in devices.json, using template IP {ip}")
        by_prefix[prefix] = (ip, key)
    for line in tmpl.splitlines():
        done = False
        for prefix, (ip, key) in by_prefix.items():
            if line.startswith(f"#define {prefix}_IP "):
                lines.append(f'#define {prefix}_IP "{c_escape(ip)}"'); done = True; break
            if line.startswith(f"#define {prefix}_KEY "):
                lines.append(f'#define {prefix}_KEY "{c_escape(key)}"'); done = True; break
        if not done and line.startswith("#define WIFI_SSID "):
            lines.append(f'#define WIFI_SSID "{c_escape(ssid)}"'); done = True
        if not done and line.startswith("#define WIFI_PASS "):
            lines.append(f'#define WIFI_PASS "{c_escape(passwd)}"'); done = True
        if not done:
            lines.append(line)
    dest.write_text("\n".join(lines) + "\n")
    print(f"WiFi: SSID={ssid if ssid != PLACEHOLDER_SSID else '(not set)'} "
          f"password={'set' if passwd != PLACEHOLDER_PASS else '(not set)'}")
    print(f"wrote {dest} — check it, then DO NOT commit it.")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
