"""Two PAL instances. Check the rescue and the player's actual landing after it."""
import argparse
import os
from pathlib import Path
import re
import secrets
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CAVE = r"Levels\Earth\Cavern\nitrocav"
BEACH = r"Levels\Earth\Hub\Beach"
# Survivor first, then player taking the hit.
CASES = {
    "roll": (r"Levels\Earth\Cavern\tunnel01", "wait16", "wait1.7,lethal"),
    "tied": (CAVE, "wait1,goto:130.3:-21:-168.4,wait16", "wait4,lethal"),
    "void": (CAVE, "wait2,goto:130.3:-21:-168.4", "wait2,goto:130.1:-62.4:-145.9"),
    "linked": (CAVE, "wait2,goto:130.3:-21:-168.4", "wait.35,fly:100:-60:-115:15"),
    "air": (BEACH, "wait4,fly:6:35:-39:3", "wait3,lethal"),
}


def run(exe, iso, case, victim):
    work = Path(tempfile.mkdtemp(prefix="coop-field-"))
    print(case, victim, work, flush=True)
    room = secrets.token_hex(16)
    level, safe, danger = CASES[case]
    jobs = {}
    try:
        for side in ("host", "guest"):
            home = work / side
            settings = home / "Crash Twinsanity"
            settings.mkdir(parents=True)
            (settings / "options.txt").write_text("pause_on_focus_loss=0\nskip_cutscenes=1\nrefresh_60hz=1\n")
            env = {k: v for k, v in os.environ.items() if not k.startswith(("TWIN_", "CTCOOP_"))}
            env.update(APPDATA=str(home), HOME=str(home), CTCOOP_ROOM=room, CTCOOP_PEER="127.0.0.1",
                       TWINSANITY_AUDIO="off", TWIN_SWEEP_IDLE="1", TWIN_SWEEP_LEVEL=level, TWIN_SCALE="1",
                       TWIN_SWEEP_TIMEOUT="70", TWIN_SWEEP_SECONDS="16",
                       TWIN_HOP=danger if side == victim else safe)
            env["CTCOOP_GUEST" if side == "guest" else "CTCOOP_SYNC"] = "1"
            if case in ("roll", "tied"):
                env["TWIN_SWEEP_PAIRING"] = "3:0:1" if case == "roll" else "4:0:1"
                if case == "roll":
                    # The unattended survivor can roll off the track after 8s.
                    env["TWIN_SWEEP_SECONDS"] = "8"
                if side != victim:
                    env["TWIN_COOP_RESCUE_SHOT"] = str(home / "timer.png")
            if case == "linked" and side == victim:
                env.update(TWIN_PAD_SCRIPT_TIME="1",
                           TWIN_PAD_SCRIPT="0.32-0.65:square;0.85-1.15:square;1.5-1.8:square")
            with (home / "log.txt").open("wb") as output:
                jobs[side] = subprocess.Popen([exe, "--headless", "--quiet-stubs", "--iso", iso],
                                              cwd=home, env=env, stdout=output, stderr=subprocess.STDOUT,
                                              creationflags=subprocess.CREATE_NO_WINDOW)
        for side, game in jobs.items():
            assert game.wait(timeout=130) == 0, work
            text = (work / side / "log.txt").read_text(errors="replace")
            assert "coop: playing together" in text and "state playing (12)" in text, work
            if case in ("roll", "tied"):
                assert "UDP timeout" not in text and "pose expired" not in text, work
                if side != victim:
                    assert re.search(r"HUD local .* peer \d+/\d+/2/", text), work
                    timer = re.search(r"revive HUD ms=(\d+)", text)
                    assert timer and 0 < int(timer[1]) <= 5000, work
                elif case == "roll":
                    assert "field down duration=5000 lives=5 paired=0 vehicle=1" in text, work
                    assert "coop: spectating camera" in text and "field failed" not in text, work
                    assert text.index("field checkpoint reason=veiculo") < text.index("game: restarting"), work
                    times = [float(re.search(r"\[\s*(\d+\.\d+)\] coop: field "+event, text)[1])
                             for event in ("down", "checkpoint")]
                    assert 4.98 <= times[1]-times[0] < 6.0, work
                    print(f"Rollerbrawl checkpoint after {times[1]-times[0]:.3f}s", flush=True)
                    continue
            assert "game: restarting" not in text and "field checkpoint" not in text, work
            if side != victim:
                assert "field down" not in text, work
                continue
            paired = int(case in ("linked", "tied"))
            # The linked follower's orientation can put its feet over an edge.
            # In that case both must land together at the last supported spot.
            fallback = "field revived where=ground" in text
            expected = "ground" if case == "air" or (paired and fallback) else "partner"
            assert text.count("field down") == text.count("field landed") == 1, work
            assert f"field down duration=5000 lives=5 paired={paired}" in text, work
            assert "coop: spectating camera" in text, work
            assert f"field revived where={expected} lives=5 paired={paired}" in text, work
            down, up = [float(re.search(r"\[\s*(\d+\.\d+)\] coop: field "+event, text)[1])
                        for event in ("down", "revived")]
            assert 4.98 <= up-down < 6.0, work
            match = re.search(r"field landed at ([-.\d]+) ([-.\d]+) ([-.\d]+) paired=(\d) lives=(\d+)", text)
            assert match and match.group(4, 5) == (str(paired), "5"), work
            x, y, z = map(float, match.group(1, 2, 3))
            if paired and fallback:
                assert abs(x-100) < 1 and abs(y+60.03) < 1 and abs(z+115) < 2, work
            elif level == CAVE:
                assert abs(x-130.3) < 1 and abs(y+22.2) < 1 and abs(z+168.4) < 1, work
            else:
                assert abs(y+.42) < 1, work
            print(f"{expected} landing at {x}, {y}, {z} after {up-down:.3f}s", flush=True)
    finally:
        for game in jobs.values():
            if game.poll() is None:
                game.terminate()
                game.wait()
    print("PASS", case, victim, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("iso", type=Path)
    parser.add_argument("--exe", type=Path, default=ROOT / "build/native/cmake/CrashTwinsanity.exe")
    parser.add_argument("--case", choices=CASES)
    parser.add_argument("--victim", choices=("host", "guest"), default="guest")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="coop-field-bin-") as folder:
        # Omit portable.txt so the two test profiles stay away from the user's files.
        exe = Path(folder) / args.exe.name
        for item in (args.exe.name, "avcodec-63.dll", "avutil-61.dll", "swresample-7.dll", "SDL3.dll"):
            shutil.copyfile(args.exe.parent / item, exe.parent / item)
        shutil.copytree(args.exe.parent / "fonts", exe.parent / "fonts")
        for case in ([args.case] if args.case else CASES):
            run(exe, args.iso.resolve(), case, args.victim)
