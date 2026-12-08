#!/usr/bin/env python3
import io
import json
import os
import re
import shutil
import sys

try:
    sys.stdout.reconfigure(encoding="utf-8")
except Exception:
    pass

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
WEB_FW = os.path.join(ROOT, "web", "fw")
CONFIG_H = os.path.join(ROOT, "firmware", "src", "config.h")

def fw_version():
    txt = io.open(CONFIG_H, encoding="utf-8").read()
    m = re.search(r'define\s+FW_VERSION\s+"([^"]+)"', txt)
    return m.group(1) if m else "0.0.0"

def main():
    env = sys.argv[1] if len(sys.argv) > 1 else "esp32c3"
    build = os.path.join(ROOT, "firmware", ".pio", "build", env)
    if not os.path.isdir(build):
        print("%s not found - run  cd firmware && pio run  first" % build)
        return 1

    out = {}
    for key, name in (("app", "firmware.bin"), ("factory", "firmware.factory.bin")):
        src = os.path.join(build, name)
        if not os.path.isfile(src):
            print("%s not found in %s" % (name, build))
            return 1
        if not os.path.isdir(WEB_FW):
            os.makedirs(WEB_FW)
        shutil.copy2(src, os.path.join(WEB_FW, name))
        out[key] = name
        out[key + "_size"] = os.path.getsize(src)
        print("copied %s (%.2f MB)" % (name, out[key + "_size"] / 1048576.0))

    manifest = {
        "version": fw_version(),
        "app": out["app"],
        "factory": out["factory"],
        "app_size": out["app_size"],
        "factory_size": out["factory_size"],
        "chip": "esp32c3",
        "app_offset": "0x10000",
        "factory_offset": "0x0",
    }
    path = os.path.join(WEB_FW, "manifest.json")
    io.open(path, "w", encoding="utf-8", newline="\n").write(
        json.dumps(manifest, indent=2) + "\n")
    print("wrote manifest.json for version %s" % manifest["version"])
    return 0

if __name__ == "__main__":
    sys.exit(main())
