"""Sign the CYD firmware.bin after linking when a local or CI key is configured."""
import os
from pathlib import Path
import subprocess

Import("env")

project = Path(env.subst("$PROJECT_DIR"))
private_dir = Path(os.environ["LOCALAPPDATA"]) if os.environ.get("LOCALAPPDATA") else Path.home() / ".config"
configured_key = os.environ.get("DESKBUDDY_OTA_KEY_FILE")
key = Path(configured_key).expanduser() if configured_key else private_dir / "DeskBuddy" / "ota-signing.pem"


def sign_binary(source, target, env):
    image = Path(target[0].get_abspath())
    subprocess.run([
        env.subst("$PYTHONEXE"), str(project / "tools" / "firmware_package.py"),
        "sign", str(image), str(key), str(image), "--universal",
    ], check=True)


if configured_key or key.is_file():
    env.Depends("$BUILD_DIR/${PROGNAME}.bin", [str(key), str(project / "tools" / "firmware_package.py")])
    env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", sign_binary)
