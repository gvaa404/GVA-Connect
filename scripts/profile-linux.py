#!/usr/bin/env python3
"""Sample the actual desktop process with isolated data and Qt's offscreen backend."""
import os
from pathlib import Path
import subprocess
import tempfile
import time
import sys

mode = sys.argv[1] if len(sys.argv) > 1 else "Release"
if mode not in ("Debug", "Release"):
    raise SystemExit("Use Debug or Release")
app = Path(__file__).resolve().parents[1] / "build" / mode / "gva-connect"
with tempfile.TemporaryDirectory() as work:
    env = dict(os.environ, QT_QPA_PLATFORM="offscreen", HOME=work,
               XDG_CONFIG_HOME=work, XDG_DATA_HOME=work, XDG_STATE_HOME=work,
               XDG_RUNTIME_DIR=work)
    start = time.monotonic()
    proc = subprocess.Popen([app], env=env)
    try:
        log = Path(work) / "gva-connect" / "desktop.log"
        def ticks():
            values = Path(f"/proc/{proc.pid}/stat").read_text().split()
            return int(values[13]) + int(values[14])
        while time.monotonic() - start < 8:
            if log.exists() and '"ready"' in log.read_text():
                break
            time.sleep(.02)
        else:
            raise SystemExit("Window did not reach the event loop")
        print(f"{mode}, offscreen startup {time.monotonic()-start:.3f} s")
        time.sleep(1)
        begin, cpu = time.monotonic(), ticks()
        time.sleep(5)
        if proc.poll() is not None:
            raise SystemExit("Application exited early")
        elapsed = time.monotonic() - begin
        used = (ticks() - cpu) / os.sysconf("SC_CLK_TCK")
        print(f"Idle over {elapsed:.1f} s: {used / elapsed * 100:.2f}% of one CPU")
        print(next(line for line in Path(f"/proc/{proc.pid}/status").read_text().splitlines()
                   if line.startswith("VmRSS:")))
    finally:
        proc.terminate()
        proc.wait(timeout=5)
