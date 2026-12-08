"""Rough check of the web page without opening a browser:
   - every id the JS reaches with $('x') must exist in the HTML
   - ids in the HTML that are never used (warning only)
   - every JSON message type the firmware sends must have a case in the page
run:  python tools/dev/check_page.py
"""
import io
import os
import re
import sys

try:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
except Exception:
    pass

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
PAGE = os.path.join(ROOT, "web", "index.html")
PROTO = os.path.join(ROOT, "firmware", "src", "proto.cpp")

def main():
    html = io.open(PAGE, encoding="utf-8").read()
    ids_in_html = set(re.findall(r'id="([A-Za-z0-9_-]+)"', html))
    ids_used = set(re.findall(r"\$\('([A-Za-z0-9_-]+)'\)", html))
    missing = sorted(ids_used - ids_in_html)
    unused = sorted(ids_in_html - ids_used)

    proto_src = io.open(PROTO, encoding="utf-8").read()
    types_fw = set(re.findall(r'type[^a-z]{1,6}([a-z_]+)', proto_src))
    types_fw.discard("type")
    types_page = set(re.findall(r"case '([a-z_]+)':", html))
    unhandled = sorted(types_fw - types_page)

    ok = True
    if missing:
        ok = False
        print("ERROR: JS refers to ids that do not exist in the HTML:", ", ".join(missing))
    if unhandled:
        print("WARN: firmware message types with no handler in the page:", ", ".join(unhandled))
    if unused:
        print("note: ids present in HTML but never used from JS:", ", ".join(unused))
    print("ids used: %d, ids in html: %d, message types: %d" %
          (len(ids_used), len(ids_in_html), len(types_fw)))
    print("PAGE CHECK OK" if ok else "PAGE CHECK FAILED")
    return 0 if ok else 1

if __name__ == "__main__":
    sys.exit(main())
