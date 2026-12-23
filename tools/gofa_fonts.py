"""Subset existing LVGL 8.3.11 fonts without rerasterizing or changing glyph metrics."""
from pathlib import Path
from itertools import groupby
import re

ROOT = Path(__file__).resolve().parents[1]


def values(src, name):
    body = re.search(r"\b" + name + r"\[\]\s*=\s*\{(.*?)\};", src, re.S)[1]
    return [int(n, 0) for n in re.findall(r"-?0x[\da-fA-F]+|-?\d+", re.sub(r"/\*.*?\*/", "", body, flags=re.S))]


def compressed(data, width, height):
    """LVGL 8's 4-bit row XOR filter and run-length stream (bitmap_format=1)."""
    pixels = [px for byte in data for px in (byte >> 4, byte & 15)][:width * height]
    filtered = [px ^ (pixels[i-width] if i >= width else 0) for i, px in enumerate(pixels)]
    bits = ""
    for px, run in groupby(filtered):
        count = len(list(run))
        while count:
            # After a long run the next pixel is always read literally.
            n = min(count, 75)
            bits += f"{px:04b}"
            if n >= 2:
                bits += f"{px:04b}"
                if n < 13:
                    bits += "1" * (n-2) + "0"
                else:
                    bits += "1" * 11 + f"{n-12:06b}"
            count -= n
    return [int(bits[i:i+8].ljust(8, "0"), 2) for i in range(0, len(bits), 8)]


def compact_kern(advances, matrix):
    """Group glyphs only if every pair keeps its original LVGL pixel advance."""
    def merge(lines):
        groups, ids = [], []
        for line in lines:
            if all(a <= 0 <= b for a, b in line):
                ids.append(0)
                continue
            for i, group in enumerate(groups):
                if all(a <= d and c <= b for (a, b), (c, d) in zip(group, line)):
                    groups[i] = [(max(a, c), min(b, d)) for (a, b), (c, d) in zip(group, line)]
                    ids.append(i + 1)
                    break
            else:
                groups.append(line)
                ids.append(len(groups))
        return ids, groups

    # At kern_scale 16 LVGL 8.3.11 rounds (advance + kern + 8) >> 4.
    # The 16 adjustments in this closed interval yield the same result.
    intervals = []
    for w, row in zip(advances, matrix):
        lows = [((w + k + 8) // 16) * 16 - w - 8 for k in row]
        intervals.append([(v, v + 15) for v in lows])
    left, rows = merge(intervals)
    right, cols = merge(zip(*rows))
    pairs = [max(a, min(0, b)) for row in zip(*cols) for a, b in row]
    assert left[1] == 0  # space, also used with double advance for tab
    for w, row, l_id in zip(advances, matrix, left):
        for old, r_id in zip(row, right):
            new = pairs[(l_id - 1) * len(cols) + r_id - 1] if l_id and r_id else 0
            assert -128 <= new <= 127 and (w + 8 + old) // 16 == (w + 8 + new) // 16
    return left, right, pairs


def subset(path, size, keep):
    src = path.read_text(encoding="utf8")
    glyphs = re.findall(r"\{\.bitmap_index = (\d+), ([^}]+)\}", src)
    raw = values(src, "glyph_bitmap")
    codes = [0, *range(32, 127)] + [176 + x for x in values(src, "unicode_list_1")]
    assert len(codes) == len(glyphs) == 158 and set(keep).issubset(codes)
    indices = [0] + [codes.index(ch) for ch in sorted(keep)]
    packed, desc = [], []
    for i in indices:
        start = int(glyphs[i][0])
        end = int(glyphs[i + 1][0]) if i + 1 < len(glyphs) else len(raw)
        desc.append("{.bitmap_index = %d, %s}" % (len(packed), glyphs[i][1]))
        bitmap = raw[start:end]
        if size < 28:
            width, height = map(int, re.findall(r"\.box_[wh] = (\d+)", glyphs[i][1]))
            bitmap = compressed(bitmap, width, height)
        packed.extend(bitmap)

    # Drop unused pairs and compact the remainder without changing rendered spacing.
    kern = values(src, "kern_class_values")
    assert len(kern) == 61 * 49 and ".kern_scale = 16" in src
    left, right = (values(src, "kern_" + side + "_class_mapping") for side in ("left", "right"))
    widths = [int(re.search(r"\.adv_w = (\d+)", glyphs[i][1])[1]) for i in indices]
    matrix = [[kern[(left[i]-1)*49 + right[j]-1] if left[i] and right[j] else 0
               for j in indices] for i in indices]
    left, right, pairs = compact_kern(widths, matrix)
    name = "lv_font_montserrat_" + str(size) + ("_compressed" if size == 28 else "")
    prefix = "f%d_" % size

    def array(kind, label, data):
        out = ["static const %s %s%s[] = {" % (kind, prefix, label)]
        for i in range(0, len(data), 20):
            out.append(", ".join(map(str, data[i:i+20])) + ",")
        return "\n".join(out) + "\n};\n"

    # LVGL reads one byte ahead when a bit field ends on a byte boundary.
    result = array("uint8_t", "pixels", packed + [0])
    result += array("lv_font_fmt_txt_glyph_dsc_t", "glyphs", desc)
    result += array("uint16_t", "unicode", [c - min(keep) for c in sorted(keep)])
    result += array("uint8_t", "left", left) + array("uint8_t", "right", right)
    result += array("int8_t", "kern", pairs or [0])
    result += f"""
static const lv_font_fmt_txt_cmap_t {prefix}map = {{
    .range_start={min(keep)}, .range_length={max(keep)-min(keep)+1}, .glyph_id_start=1,
    .unicode_list={prefix}unicode, .list_length={len(keep)}, .type=LV_FONT_FMT_TXT_CMAP_SPARSE_TINY
}};
static const lv_font_fmt_txt_kern_classes_t {prefix}classes = {{
    .class_pair_values={prefix}kern, .left_class_mapping={prefix}left, .right_class_mapping={prefix}right,
    .left_class_cnt={max(left)}, .right_class_cnt={max(right)}
}};
static lv_font_fmt_txt_glyph_cache_t {prefix}cache;
static const lv_font_fmt_txt_dsc_t {prefix}dsc = {{
    .glyph_bitmap={prefix}pixels, .glyph_dsc={prefix}glyphs, .cmaps=&{prefix}map,
    .kern_dsc=&{prefix}classes, .kern_scale=16, .cmap_num=1, .bpp=4, .kern_classes=1,
    .bitmap_format=1, .cache=&{prefix}cache
}};
"""
    public = src[src.index("const lv_font_t " + name + " = "):].split("};", 1)[0]
    public = re.sub(r"#else.*?#endif", "", public, flags=re.S).replace("&font_dsc", "&" + prefix + "dsc")
    return result + public + "};\n"


def generate(lvgl, output):
    font = lvgl / "src/font"
    symbols = (font / "lv_symbol_def.h").read_text(encoding="utf8")
    files = [p for p in (ROOT / "src").glob("*") if p.suffix in (".h", ".cpp")]
    used = set(re.findall(r"LV_SYMBOL_\w+", "\n".join(p.read_text(encoding="utf8") for p in files)))
    icons = {int(re.search(r"#define " + key + r'\s+"[^"]+".*?0x([\dA-Fa-f]+)', symbols)[1], 16)
             for key in used}
    regular = set(range(32, 127)) | icons | {176, 0x2022}
    numeric = set(map(ord, " 0123456789.%:-+°C"))
    code = "".join(subset(font / f"lv_font_montserrat_{size}.c", size, regular) for size in (12, 14, 16, 20))
    code += subset(font / "lv_font_montserrat_28_compressed.c", 28,
                   numeric | set(map(ord, "OnlineOffkmh/")) | {0xF293})
    code += subset(ROOT / "src/fonts/desk_montserrat_48.c", 48, numeric)
    if not output.exists() or output.read_text(encoding="utf8") != code:
        output.write_text(code, encoding="utf8")
