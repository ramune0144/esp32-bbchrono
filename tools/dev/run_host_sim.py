"""Build and run the host simulator (needs g++ on PATH).

    python tools/dev/run_host_sim.py

It compiles the real firmware timing/measurement code against the stub
headers in firmware/test_host/stub and feeds synthetic gate pulses through
the real ISR, so the logic can be checked before any hardware exists.
"""
import os
import subprocess
import sys

try:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
except Exception:
    pass

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
FW = os.path.join(ROOT, "firmware")
OUT = os.path.join(FW, "test_host", "sim.exe" if os.name == "nt" else "sim")

SOURCES = [
    os.path.join(FW, "test_host", "sim_main.cpp"),
    os.path.join(FW, "test_host", "stub", "stub_defs.cpp"),
    os.path.join(FW, "src", "gates.cpp"),
    os.path.join(FW, "src", "measure.cpp"),
    os.path.join(FW, "src", "storage.cpp"),
    os.path.join(FW, "src", "proto.cpp"),
    os.path.join(FW, "src", "net.cpp"),
    os.path.join(FW, "src", "selftest.cpp"),
    os.path.join(FW, "lib", "shotmath", "shotmath.cpp"),
]

INCLUDES = [os.path.join(FW, "test_host", "stub"), os.path.join(FW, "src"),
            os.path.join(FW, "lib", "shotmath"), os.path.join(FW, "lib", "qr")]

def main():
    cmd = ["g++", "-std=c++14", "-O1", "-DCHRONO_HOST_TEST"]
    for i in INCLUDES:
        cmd += ["-I", i]
    cmd += ["-o", OUT] + SOURCES
    print("building host simulator ...")
    r = subprocess.run(cmd)
    if r.returncode:
        return r.returncode
    return subprocess.run([OUT]).returncode

if __name__ == "__main__":
    sys.exit(main())
