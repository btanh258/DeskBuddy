"""Generate the Vietnamese glyphs used alongside LVGL's Montserrat fonts."""

import argparse
from pathlib import Path
import subprocess


ROOT = Path(__file__).resolve().parents[1]
FONT = Path(".pio/libdeps/desk-buddy-cyd/lvgl/scripts/built_in_font/Montserrat-Medium.ttf")
RANGES = "0xC0-0xC3,0xC8-0xCA,0xCC-0xCD,0xD2-0xD5,0xD9-0xDA,0xDD,0xE0-0xE3,0xE8-0xEA,0xEC-0xED,0xF2-0xF5,0xF9-0xFA,0xFD,0x102-0x103,0x110-0x111,0x128-0x129,0x168-0x169,0x1A0-0x1A1,0x1AF-0x1B0,0x1EA0-0x1EF9,0x2026"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--converter-script", type=Path, help="Use a specific lv_font_conv.js with Node.js")
    args = parser.parse_args()
    converter = ["node", str(args.converter_script.resolve())] if args.converter_script else ["lv_font_conv"]
    for size in (12, 14, 16, 20):
        name = f"desk_font_vi_{size}"
        output = Path(f"src/fonts/{name}.c")
        subprocess.run(
            [*converter, "--font", str(FONT), "--range", RANGES,
             "--size", str(size), "--bpp", "4", "--format", "lvgl", "--no-kerning",
             "--lv-include", "lvgl.h", "--lv-fallback", f"lv_font_montserrat_{size}",
             "--output", output.as_posix()],
            cwd=ROOT, check=True,
        )
        generated = ROOT / output
        generated.write_bytes(generated.read_bytes().rstrip() + b"\n")


if __name__ == "__main__":
    main()
