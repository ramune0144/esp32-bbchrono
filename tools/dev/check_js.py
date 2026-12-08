"""Pull the <script> blocks out of the web pages and let node check their syntax.

    python tools/dev/check_js.py
"""
import io
import os
import subprocess
import sys
import tempfile

try:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
except Exception:
    pass

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
PAGES = ["index.html", "flash.html"]

def check_page(name):
    """Extract every <script> block on the page for node to syntax check."""
    path = os.path.join(ROOT, "web", name)
    if not os.path.exists(path):
        print("MISS %s" % name)
        return 1
    html = io.open(path, encoding="utf-8").read()
    rc, nblock, pos = 0, 0, 0
    while True:
        i = html.find("<script", pos)
        if i < 0:
            break
        head_end = html.index(">", i)
        head = html[i:head_end]
        a = head_end + 1
        b = html.index("</script>", a)
        pos = b
        if "src=" in head:
            continue
        js = html[a:b]
        ext = ".mjs" if "module" in head else ".js"
        nblock += 1
        tmp = os.path.join(tempfile.gettempdir(),
                           "chrono_check_%s_%d%s" % (name.split(".")[0], nblock, ext))
        io.open(tmp, "w", encoding="utf-8", newline="\n").write(js)
        r = subprocess.run(["node", "--check", tmp])
        os.remove(tmp)
        print("  %s  %s block %d (%d chars)"
              % ("ok  " if r.returncode == 0 else "FAIL", name, nblock, len(js)))
        rc |= r.returncode
    if nblock == 0:
        print("  %s has no inline <script>" % name)
    return rc

def main():
    rc = 0
    for name in PAGES:
        rc |= check_page(name)
    print("JS SYNTAX OK" if rc == 0 else "JS SYNTAX FAILED")
    for f in ["manifest.webmanifest", "sw.js", "icons/icon-192.png",
              "icons/icon-512.png", "vendor/esptool-js-0.7.1.bundle.js",
              "fw/manifest.json"]:
        p = os.path.join(ROOT, "web", f)
        print(("  ok   " if os.path.exists(p) else "  MISS ") + f)
    if os.path.exists(os.path.join(ROOT, "web", "manifest.webmanifest")):
        import json
        json.load(io.open(os.path.join(ROOT, "web", "manifest.webmanifest"), encoding="utf-8"))
        print("  manifest is valid JSON")
    return rc

if __name__ == "__main__":
    sys.exit(main())
