"""Match the NimBLE 2.3.7 GAP declaration to its uint8_t definition for LTO."""
from pathlib import Path
import re

Import("env")


def gap_source(build_env, node):
    source = Path(node.srcnode().get_abspath())
    if "NimBLE-Arduino" not in source.parts:
        return node
    text = source.read_text(encoding="utf8")
    old = "extern int is_ble_hs_resolv_enabled(void);"
    if text.count(old) != 1:
        raise RuntimeError("Review NimBLE GAP fix when upgrading")
    text = text.replace(old, old.replace("int ", "uint8_t "))
    # Keep local includes relative to the original file, not the build directory.
    text = re.sub(r'#include "([^/"]+\.h)"',
                  lambda m: '#include "' + (source.parent / m[1]).as_posix() + '"', text)
    path = Path(build_env.subst("$BUILD_DIR")) / "gofa_gap.c"
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.exists() or path.read_text(encoding="utf8") != text:
        path.write_text(text, encoding="utf8")
    return build_env.File(str(path))


env.AddBuildMiddleware(gap_source, "*ble_gap.c")
