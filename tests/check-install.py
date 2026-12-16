#!/usr/bin/env python3
"""Exercise a user-level install and uninstall under a disposable home directory."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as work:
    home = Path(work)
    env = dict(os.environ, HOME=work)
    def run(name, expected=0, answer=""):
        result = subprocess.run([root / "scripts" / name], cwd=root, env=env,
                                input=answer, text=True, capture_output=True)
        if result.returncode != expected:
            raise RuntimeError(result.stdout + result.stderr)

    binary = home / ".local/bin/gva-connect"
    launcher = home / ".local/share/applications/gva-connect.desktop"
    icon = home / ".local/share/icons/hicolor/scalable/apps/gva-connect.svg"
    run("install-linux.sh")
    assert os.access(binary, os.X_OK) and launcher.is_file() and icon.is_file()
    run("install-linux.sh", 1)
    run("uninstall-linux.sh", answer="n\n")
    original = launcher.read_bytes()
    launcher.write_bytes(original + b"\n")
    run("uninstall-linux.sh", 1, "y\n")
    assert binary.exists() and launcher.exists()
    launcher.write_bytes(original)
    run("uninstall-linux.sh", answer="y\n")
    assert not any(path.exists() for path in (binary, launcher, icon))
    print("PASS: private install, collision refusal, cancellation, modification guard and uninstall")
