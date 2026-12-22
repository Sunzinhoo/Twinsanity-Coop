"""PAL scene history tests with two isolated games and the real skip input."""
import argparse
import os
from pathlib import Path
import re
import secrets
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
AKU = "tell:act_beach_aku_cutscene_director"
TRAINING = "tell:act_beach_training_cutscene_director1"
CASES = ("replay", "replay_host", "training", "restart", "checkpoint", "reverse", "natural", "together", "guest_first", "wait", "one", "boss")


def configure(env, case, first):
    env.update(TWIN_SWEEP_LEVEL=r"Levels\Earth\Hub\beach", TWIN_SKIP_TEST=".4",
               TWIN_SWEEP_SECONDS="21", TWIN_HOP="wait3," + (AKU if first else TRAINING + ",wait5," + AKU))
    if case in ("replay", "replay_host", "training", "restart"):
        # HubA's checkpoint lies inside the first of three copies of graph 3487.
        path = "wait3,goto:-4:0:-25,wait2,"
        if case == "training":
            path += "wait12" if first else "goto:-16.6:2.2:35.2,wait10"
        elif case == "restart":
            path += "lethal,wait6"
        else:
            path += "hubb,wait12" if first else "wait4,lethal,wait6"
        env.update(TWIN_SWEEP_LEVEL=r"Levels\Earth\Hub\HubA", TWIN_HOP=path, TWIN_SWEEP_SECONDS="23")
    elif case == "checkpoint":
        # Different initial directors let just one player finish Aku's scene.
        # Both fall. The other player then reaches Aku after the native restart.
        env["TWIN_HOP"] = "wait3," + (AKU if first else TRAINING) + ",wait2,lethal"
        if not first:
            env["TWIN_HOP"] += ",wait3," + AKU
        env["TWIN_SWEEP_SECONDS"] = "23"
    elif case == "natural":
        if first:
            del env["TWIN_SKIP_TEST"]
        env["TWIN_SWEEP_SECONDS"] = "36"
    elif case in ("together", "guest_first"):
        env["TWIN_HOP"] = ("wait2," if first else "wait7,") + AKU
    elif case == "wait":
        env.update(TWIN_HOP="wait2," + AKU if first else "wait30", TWIN_SWEEP_SECONDS="15")
    elif case == "one":
        env.update(TWIN_HOP="wait3," + AKU, TWIN_SWEEP_SECONDS="10")
        if not first:
            del env["TWIN_SKIP_TEST"]
    elif case == "boss":
        env.update(TWIN_SWEEP_LEVEL=r"Levels\Earth\Hub\bossarea", TWIN_SWEEP_SECONDS="19",
                   TWIN_HOP=("wait2," if first else "wait7,") + "goto:-2.6:-16.5:-2.5")


def check(case, first, late):
    release = "coop: scene released partner finished"
    for log in (first, late):
        assert "coop: playing together" in log and "status 0" in log
        assert "scene released offline" not in log
    if case in ("replay", "replay_host", "training", "restart"):
        for log in (first, late):
            assert "scene released together" in log and "skip approved (2/2)" in log
        keys = re.findall(r"scene waiting graph=3487 key=(\d+)", late)
        assert len(keys) == 2, keys
        if case == "training":
            assert keys[0] != keys[1]
            assert late.count("scene released") == 1 and late.count("scene completed") == 1
        elif case == "restart":
            for log in (first, late):
                assert "game: restarting" in log and log.count("skip approved (2/2)") == 2
                assert log.count("scene released together") == 2 and release not in log
        else:
            assert keys[0] == keys[1] and "the player in levels\\earth\\hub\\hubb" in first
            assert release not in first and late.count(release) == 1
            before, after = late.split(release)
            assert before.index("scene completed") < before.index("game: restarting") < before.rindex("scene waiting")
            assert after.index("skip approved (1/1)") < after.index("scene completed") < after.index("game: playing")
            assert "game: restarting" not in after
    elif case == "wait":
        assert "scene waiting" in first and "scene released" not in first
        assert "game: a cutscene" not in first
    elif case in ("one", "together", "guest_first", "boss"):
        if case in ("together", "guest_first"):
            for text, flags in ((first, "local=1 peer=0"), (late, "local=0 peer=1")):
                start = text.index("waiting bubbles " + flags)
                end = text.index("waiting bubbles local=0 peer=0", start)
                assert end < text.index("skip approved (2/2)")
        for log in (first, late):
            assert "scene released together" in log and release not in log
            assert "skip available (duo)" in log and "skip approved (1/1)" not in log
            if case == "one":
                assert "skip approved" not in log
            else:
                assert "skip approved (2/2)" in log
            if case == "boss":
                assert log.index("circle released (dupla no circulo)") < log.index("game: a cutscene")
                assert "boss released (dupla pronta)" in log and "scene completed" not in log
        if case == "one":
            assert "space vote (duo)" in first and "space vote" not in late
    else:
        key = re.search(r"scene completed key=(\d+)", first)[1]
        assert release not in first and late.count(release) == 1
        before, after = late.split(release)
        assert "scene completed key=" + key not in before
        assert "scene completed key=" + key in after and "skip approved (1/1)" in after
        assert "game: playing" in after and "game: restarting" not in after
        if case == "checkpoint":
            for log in (first, before):
                assert log.index("scene completed") < log.index("field failed both") < log.index("game: restarting")
            assert before.index("game: restarting") < before.rindex("scene waiting")
        if case == "natural":
            assert "skip approved" not in first
            assert int(re.search(r" after (\d+) ms", after)[1]) > 1000


def run(exe, iso, case):
    work = Path(tempfile.mkdtemp(prefix="coop-scenes-"))
    print(case, work, flush=True)
    room = secrets.token_hex(16)
    jobs = {}
    try:
        for side in ("host", "guest"):
            home = work / side
            settings = home / "Crash Twinsanity"
            settings.mkdir(parents=True)
            (settings / "options.txt").write_text("pause_on_focus_loss=0\nskip_cutscenes=1\nrefresh_60hz=1\n")
            env = {k: v for k, v in os.environ.items() if not k.startswith(("TWIN_", "CTCOOP_"))}
            env.update(APPDATA=str(home), HOME=str(home), CTCOOP_ROOM=room, CTCOOP_PEER="127.0.0.1",
                       TWINSANITY_AUDIO="off", TWIN_SWEEP_IDLE="1", TWIN_SCALE="1",
                       TWIN_SWEEP_TIMEOUT="75")
            env["CTCOOP_GUEST" if side == "guest" else "CTCOOP_SYNC"] = "1"
            configure(env, case, side == ("guest" if case in ("reverse", "replay_host", "guest_first") else "host"))
            with (home / "log.txt").open("wb") as output:
                jobs[side] = subprocess.Popen([exe, "--headless", "--quiet-stubs", "--iso", iso],
                                              cwd=home, env=env, stdout=output, stderr=subprocess.STDOUT,
                                              creationflags=subprocess.CREATE_NO_WINDOW)
        logs = {}
        for side, game in jobs.items():
            assert game.wait(timeout=130) == 0, work
            logs[side] = (work / side / "log.txt").read_text(errors="replace")
        first, late = logs["host"], logs["guest"]
        if case in ("reverse", "replay_host", "guest_first"):
            first, late = late, first
        check(case, first, late)
    finally:
        for game in jobs.values():
            if game.poll() is None:
                game.terminate()
                game.wait()
    print("PASS", case, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("iso", type=Path)
    parser.add_argument("--exe", type=Path, default=ROOT / "build/native/cmake/CrashTwinsanity.exe")
    parser.add_argument("--case", choices=CASES)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="coop-scene-bin-") as folder:
        # Omit portable.txt so the two test profiles stay away from the user's files.
        exe = Path(folder) / args.exe.name
        for item in (args.exe.name, "avcodec-63.dll", "avutil-61.dll", "swresample-7.dll", "SDL3.dll"):
            shutil.copyfile(args.exe.parent / item, exe.parent / item)
        shutil.copytree(args.exe.parent / "fonts", exe.parent / "fonts")
        for case in ([args.case] if args.case else CASES):
            run(exe, args.iso.resolve(), case)
