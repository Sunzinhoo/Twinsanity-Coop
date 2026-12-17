"""Verify both boot paths without touching the player's saves or network."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from smoke import ROOT, EXE


def check(iso, skip):
    home = Path(tempfile.mkdtemp(prefix="boot-", dir=ROOT / "build"))
    env = dict(os.environ, HOME=str(home), APPDATA=str(home), TWINSANITY_AUDIO="off", TWIN_SCALE="1")
    for key in list(env):
        if key.startswith(("CTCOOP_", "TWIN_SWEEP_", "TWIN_PAD_SCRIPT")):
            env.pop(key)
    if skip:
        env["CTCOOP_SKIP_INTRO"] = "1"
    log = home / "log.txt"
    with log.open("wb") as out:
        game = subprocess.Popen(
            [str(EXE), "--headless", "--quiet-stubs", "--snapshots", str(home), "--iso", str(iso)],
            env=env, cwd=ROOT, stdout=out, stderr=subprocess.STDOUT, creationflags=subprocess.CREATE_NO_WINDOW)
    try:
        stop = time.monotonic() + 45
        target = "(state 8)" if skip else "(state 5)"
        while time.monotonic() < stop and game.poll() is None:
            if target in log.read_text(errors="replace"):
                time.sleep(3)
                break
            time.sleep(.2)
        data = log.read_text(errors="replace")
        assert game.poll() is None and target in data, home
        if skip:
            assert "(state 4)" not in data and "(state 5)" not in data, home
            assert "(state 10)" not in data and "(state 12)" not in data, home
            assert data.count("coop: opening main menu") == 1, home
        else:
            assert "(state 4)" in data and "coop: opening main menu" not in data, home
        print("PASS", "main menu" if skip else "normal logos", home, flush=True)
    finally:
        if game.poll() is None:
            game.terminate()
        game.wait()


if __name__ == "__main__":
    for enabled in (True, False):
        check(Path(sys.argv[1]).resolve(strict=True), enabled)
