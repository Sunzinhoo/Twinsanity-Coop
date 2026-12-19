"""PAL integration test. Check the order of the intro, combat and victory barriers with two real game instances."""
import argparse
import os
from pathlib import Path
import re
import secrets
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def run(exe, iso, case):
    guest_down = case == "rescue-guest"
    if guest_down:
        case = "rescue"
    work = Path(tempfile.mkdtemp(prefix="coop-boss-"))
    print("rescue-guest" if guest_down else case, work, flush=True)
    room = secrets.token_hex(16)
    jobs = {}
    deaths = {}
    volleys = {}
    launches = {}
    rescued = 0
    first = "guest" if case == "guest" or guest_down else "host"
    portable = tempfile.TemporaryDirectory(prefix="coop-binaries-") if (exe.parent / "portable.txt").is_file() else None
    try:
        for side in ("host", "guest"):
            home = work / side
            home.mkdir()
            binary = exe
            settings = home / "Crash Twinsanity"
            if portable:
                # Portable builds ignore APPDATA. Keep both test profiles away
                # from real saves, the launcher and each other.
                install = Path(portable.name) / side
                install.mkdir()
                binary = install / exe.name
                shutil.copyfile(exe, binary)
                for item in ("portable.txt", "avcodec-63.dll", "avutil-61.dll", "swresample-7.dll", "SDL3.dll"):
                    shutil.copyfile(exe.parent / item, install / item)
                shutil.copytree(exe.parent / "fonts", install / "fonts")
                settings = install / "User"
            settings.mkdir(parents=True)
            (settings / "options.txt").write_text("pause_on_focus_loss=0\nskip_cutscenes=1\nrefresh_60hz=1\n")
            env = {k: v for k, v in os.environ.items() if not k.startswith(("TWIN_", "CTCOOP_"))}
            env.update(APPDATA=str(home), HOME=str(home), CTCOOP_ROOM=room,
                       CTCOOP_PEER="127.0.0.1", TWINSANITY_AUDIO="off", TWIN_SWEEP_IDLE="1",
                       TWIN_SWEEP_LEVEL=r"Levels\Earth\Hub\bossarea", TWIN_SWEEP_TIMEOUT="80",
                       TWIN_SWEEP_SECONDS="34", TWIN_SCALE="1", TWIN_SKIP_TEST="0.5",
                       TWIN_WATCH="act_CORTEX_TRAINING_MINIBOSS,act_CORTEX_HOVERBOARD")
            if side == "guest":
                env["CTCOOP_GUEST"] = "1"
            if case == "outside":
                env["TWIN_SWEEP_LEVEL"] = r"Levels\Earth\Hub\Beach"
                env["TWIN_SWEEP_SECONDS"] = "12"
                if side == "guest":
                    env["TWIN_HOP"] = "wait3,fly:-26.4:2.5:-11.6:1000"
            elif case == "pause":
                env["TWIN_SWEEP_SECONDS"] = "29"
                delay = 2 if side == first else 17
                env["TWIN_HOP"] = f"wait{delay},goto:-2.6:-16.5:-2.5"
                if side == first:
                    env.update(TWIN_PAD_SCRIPT_TIME="1", TWIN_PAD_SCRIPT=(
                        "4.2-5:lx=255;6-6.2:start;9-9.3:start;13-13.9:lx=0"))
            elif case in ("robot", "retry"):
                env["TWIN_SWEEP_SECONDS"] = "71" if case == "robot" else "75"
                env["TWIN_WATCH"] = "mechabandicoot_training_miniboss"
                path = "wait2,goto:-2.6:-16.5:-2.5,battle"
                if side == first:
                    hit = "damage:act_cortex_training_miniboss"
                    path += f",wait1.1,{hit},wait5.1,{hit},wait5.1,{hit},wait10"
                else:
                    path += ",wait26"
                if case == "retry":
                    # The two game-over animations have different durations.
                    path += ",goto:9:-12:-6" if side == first else ",goto:-14:-12:-5"
                else:
                    x = "1.5" if side == first else "-6.7"
                    path += f",goto:{x}:-16.5:-4,mask,mask,mask,mask,wait10,mask,mask,mask,mask"
                env["TWIN_HOP"] = path
            elif case == "mecha":
                env["TWIN_SWEEP_SECONDS"] = "93"
                env["TWIN_WATCH"] = "mechabandicoot_training_miniboss"
                env["TWIN_HOP"] = "wait2,goto:-2.6:-16.5:-2.5,battle"
                if side == first:
                    hit = "damage:act_cortex_training_miniboss"
                    env["TWIN_HOP"] += (f",wait1.1,{hit},wait5.1,{hit},wait5.1,{hit}"
                                        ",wait1,lethal,wait11,lethal,wait26,lethal")
                else:
                    env["TWIN_HOP"] += (",wait18,lethal,wait8,saw,wait2,saw,wait2,missile,"
                                        "wait2,missile,wait2,core,wait2,core,wait2,core,wait2,lethal")
            elif case in ("arena", "bombs"):
                env["TWIN_SWEEP_SECONDS"] = "31"
                env["TWIN_WATCH"] = "act_cortex_training_miniboss"
                env["TWIN_HOP"] = "wait2,goto:-2.6:-16.5:-2.5,battle"
                if case == "arena":
                    x = "2.5" if side == first else "-7.5"
                    env["TWIN_HOP"] += f",wait1,goto:{x}:-16.5:-4"
                    env.update(TWIN_PAD_SCRIPT_TIME="1", TWIN_PAD_SCRIPT=(
                        "10-10.75:lx=0;11-11.6:cross;13-13.7:lx=255;16-16.7:lx=0" if side == first else
                        "10-10.75:lx=255;12-12.7:lx=0;14-14.7:lx=255;17-17.7:lx=0"))
                else:
                    delay = 1.1 if side == first else 8.5
                    env["TWIN_HOP"] += f",wait{delay},damage:act_cortex_training_miniboss"
            elif case == "shared":
                # Three hits total, alternating sides. Neither player wins alone.
                env["TWIN_SWEEP_SECONDS"] = "33"
                hit = "damage:act_cortex_training_miniboss"
                env["TWIN_HOP"] = "wait2,goto:-2.6:-16.5:-2.5,battle," + (
                    f"wait8.5,{hit}" if side == first else f"wait1.1,{hit},wait13,{hit}")
            elif case in ("finish", "finish-loss"):
                # Host alone can now finish Cortex. Also test the transition
                # when the guest is a ghost at the time of the final blow.
                env["TWIN_SWEEP_SECONDS"] = "32"
                hit = "damage:act_cortex_training_miniboss"
                env["TWIN_HOP"] = "wait2,goto:-2.6:-16.5:-2.5,battle"
                if side == first:
                    env["TWIN_HOP"] += f",wait1.1,{hit},wait5.1,{hit},wait5.1,{hit}"
                elif case == "finish-loss":
                    env["TWIN_HOP"] += ",wait11,lethal"
            elif case == "circle":
                env["TWIN_SWEEP_SECONDS"] = "23"
                delay = 2 if side == first else 7
                env["TWIN_HOP"] = f"wait{delay},goto:-2.6:-16.5:-2.5"
                if side == first:
                    # Use the regular stick path for both leaving and returning.
                    env.update(TWIN_PAD_SCRIPT_TIME="1", TWIN_PAD_SCRIPT="3.2-4:lx=255;9-9.9:lx=0")
            elif case in ("rescue", "death"):
                env["TWIN_SWEEP_SECONDS"] = "24"
                if case == "rescue":
                    env["TWIN_COOP_RESCUE_SHOT"] = str(home / "revive.png")
                    env["TWIN_COOP_TAG_SHOT"] = str(home / "before.png")
                env["TWIN_HOP"] = "wait2,goto:-2.6:-16.5:-2.5,battle"
                if side == first:
                    env["TWIN_HOP"] += ",wait1,lethal"
                elif case == "rescue":
                    env["TWIN_HOP"] += ",wait4.4,damage:act_cortex_training_miniboss"
                else:
                    env["TWIN_HOP"] += ",wait3,lethal"
            elif case == "disconnect" and side != first:
                # Stay in a different area until exiting normally.
                env["TWIN_SWEEP_LEVEL"] = r"Levels\Earth\Hub\Beach"
                env["TWIN_SWEEP_SECONDS"] = "14"
            else:
                delay = 2 if side == first else 9
                # Trigger the real proximity detector on the approach to Cortex.
                env["TWIN_HOP"] = f"wait{delay},goto:-2.6:-16.5:-2.5"
                if case == "guest" and side != first:
                    env["TWIN_SKIP_TEST"] = "4.5"
            log = home / "log.txt"
            with log.open("wb") as output:
                proc = subprocess.Popen([str(binary), "--headless", "--quiet-stubs", "--iso", str(iso)],
                                        env=env, cwd=home, stdout=output, stderr=subprocess.STDOUT,
                                        creationflags=subprocess.CREATE_NO_WINDOW)
                jobs[side] = proc, log
        for side, (proc, log) in jobs.items():
            assert proc.wait(timeout=150) == 0, log
            data = log.read_text(errors="replace")
            if case == "outside":
                assert "coop: playing together" in data and "coop: boss death" not in data, log
                assert ("game: restarting (state 22)" in data) == (side == "guest"), log
                continue
            if case == "disconnect" and side != first:
                assert "intro waiting" not in data and "boss waiting" not in data, log
                continue
            assert "coop: circle armed" in data and "coop: circle inside" in data, log
            reason = "parceiro desconectado" if case == "disconnect" else "dupla no circulo"
            ready = f"coop: circle released ({reason})"
            assert data.count(ready) == 1 and data.index(ready) < data.index("game: a cutscene (state 13)"), log
            if case in ("circle", "pause") and side == first:
                before = data.split(ready)[0]
                first_in = before.index("coop: circle inside")
                left = before.index("coop: circle outside")
                assert first_in < left < before.rindex("coop: circle inside"), log
                assert "pad script: from 9" in before, log
                if case == "pause":
                    assert left < before.index("game: paused") < before.rindex("coop: circle inside"), log
                    assert "coop: intro waiting" not in before, log
            if case == "disconnect":
                assert "coop: boss waiting" not in data and "coop: intro waiting" not in data, log
                continue
            # The exit also uses a cutscene (6669), possibly after the
            # platform has already dropped one player into the cavern.
            assert data.count("coop: intro waiting before cutscene 3503 ") == 1, log
            intro = re.search(r"coop: intro released \(dupla pronta\) after (\d+) ms", data)
            assert intro and data.index(ready) < data.index("coop: intro waiting") < intro.start() < data.index("game: a cutscene (state 13)"), log
            print(side, "circle confirmed before cutscene", flush=True)
            assert data.count("coop: boss waiting") == data.count("coop: boss released") == 1, log
            assert data.index("game: a cutscene") < data.index("coop: boss waiting"), log
            match = re.search(r"boss released \(dupla pronta\) after (\d+) ms", data)
            assert match, log
            print(side, "after cutscene", match[1], "ms", flush=True)
            if case == "retry":
                assert "game: restarting (state 22)" in data, log
                retry = data.split("game: restarting (state 22)", 1)[1]
                assert "coop: Mecha bar ready" in retry, log
                jumps = re.findall(r"\[\s*([\d.]+)\] mecha: move 3809 part 0 step ([12])", retry)
                assert [n for _, n in jumps[:2]] == ["1", "2"], log
                launches[side] = [float(t) for t, _ in jumps[:2]]
            elif case == "robot":
                attempt = data.split("coop: Mecha bar ready", 1)[1].split("coop: boss death")[0]
                assert set(re.findall(r"mecha: sync .*? aim (\d)", attempt)) == {"0", "1"}, log
                moves = re.findall(r"\[\s*([\d.]+)\] mecha: move (\d+) part 0 step (\d+)", attempt)
                print(side, "moves", moves, flush=True)
                assert [m for _, m, _ in moves[:6]] == ["3809","3809","3781","3781","3783","3925"], log
                launches[side] = [float(t) for t, _, _ in moves[:6]]
                volleys[side] = re.findall(r"mecha: spawn (628|600) #(\d+)", attempt)[:7]
                assert [kind for kind, _ in volleys[side]] == ["628"]*6 + ["600"], log
                if side != first:
                    errors = [float(e) for e in re.findall(r"mecha: error ([\d.]+)", attempt)]
                    assert len(errors) >= 60 and max(errors) < .01, log
                    seen = set(re.findall(r"mecha: projectile (628|600) #(\d+)", attempt))
                    assert any(k=="600" for k, _ in seen) and len(seen) >= 6, (log, seen)
                    print("positions", len(errors), "max error", max(errors), "projectiles", seen, flush=True)
            elif case == "mecha":
                source = "parceiro" if side == first else "local"
                hits = re.findall(r"coop: Mecha hit (\w+) part=(\d+) hp=(\d+)", data)
                print(side, hits, flush=True)
                assert hits == [(source, str(part), str(6-i))
                                for i, part in enumerate((105, 105, 106, 106, 59, 59, 59))], log
                assert data.count("coop: boss finish released (dupla venceu)") == 2, log
                # Stop checking the arena once the player is actually in
                # Tunnel01. Its unattended rolling section can kill Crash.
                arena, entered, _ = data.partition(r"game: the player in levels\earth\cavern\tunnel01")
                assert entered and "game: restarting (state 22)" not in arena, log
                assert "coop: victory protected graph=3501 lives=5" in data, log
                assert "coop: victory protected graph=3753 lives=5" in data, log
                after = data.split("coop: boss finish waiting graph=3753")[1]
                assert after.count("coop: boss intro 6669 ") == 1, log
                assert r"levels\earth\cavern\cavent" in after and r"levels\earth\cavern\tunnel01" in after, log
                if side == first:
                    assert "coop: Mecha hit parceiro" in data.split("coop: ghost down")[1].split("coop: ghost revived")[0], log
                    assert "coop: ghost revived lives=5" in data, log
            elif case in ("arena", "bombs"):
                attempt = data.split("coop: boss death")[0]
                assert set(re.findall(r"arena: sync .*? aim (\d)", attempt)) == {"0", "1"}, log
                if case == "bombs":
                    assert "hp=1" in attempt and "wave 3591/3591" in attempt, log
                    volleys[side] = re.findall(r"arena: spawn 598 #(\d+)", attempt)
                else:
                    launches[side] = re.findall(r"arena: spawn 622 #(\d+)", attempt)
                    assert len(launches[side]) >= 5 and len(set(launches[side])) == len(launches[side]), log
                    # Native collisions can remove a shot before the motion callback.
                    volleys[side] = dict(re.findall(r"arena: laser (\d+) (.+)", attempt))
                    print(side, len(launches[side]), "lasers", flush=True)
            elif case == "shared":
                hits = re.findall(r"coop: Cortex hit (local|parceiro) hp=(\d+)", data)
                print(side, hits, flush=True)
                a, b = ("parceiro", "local") if side == first else ("local", "parceiro")
                assert hits == [(a, "2"), (b, "1"), (a, "0")], log
                assert data.count("coop: boss finish waiting graph=3501") == 1, log
                assert data.count("coop: boss finish released (dupla venceu)") == 1, log
            elif case in ("finish", "finish-loss"):
                source = "local" if side == first else "parceiro"
                assert re.findall(rf"coop: Cortex hit {source} hp=(\d+)", data) == ["2", "1", "0"], log
                assert data.count("coop: boss finish waiting graph=3501") == 1, log
                assert data.count("coop: boss finish released (dupla venceu)") == 1, log
                if case == "finish-loss" and side != first:
                    assert data.index("coop: ghost down") < data.index("coop: Cortex hit parceiro hp=0"), log
                    assert "coop: boss death" not in data, log
            elif case == "rescue":
                shot = re.search(r"coop test: revive HUD ms=(\d+)", data)
                assert shot and (log.parent / "revive.png").exists(), log
                assert (int(shot[1]) == 0) == (side == first), log
                if side == first:
                    assert data.index("coop: ghost down") < data.index("coop: Cortex hit parceiro hp=2") < data.index("coop: ghost revived"), log
                    ghost = data.split("coop: ghost down", 1)[1].split("coop: ghost revived", 1)[0]
                    assert set(re.findall(r"arena: sync .*? aim (\d)", ghost)) == ({"0"} if guest_down else {"1"}), log
                drops = re.split(r"\[\s*(\d+\.\d+)\] coop: ghost down id=", data)
                for start, event in zip(drops[1::2], drops[2::2]):
                    revived = re.search(r"coop: ghost revived lives=(\d+)", event)
                    if revived:
                        assert re.search(r"lives=(\d+)", event)[1] == revived[1], log
                        assert "game: restarting" not in event[:revived.start()], log
                        end = re.search(r"\[\s*(\d+\.\d+)\] coop: ghost revived", event)
                        elapsed = float(end[1]) - float(start)
                        print(side, "survived", round(elapsed, 3), "seconds", flush=True)
                        assert 9.99 <= elapsed < 11, log
                        rescued += 1
                assert "(state 18)" not in data, log
            elif case == "death":
                events = re.findall(r"coop: boss death (local|parceiro) attempt=(\d+)", data)
                assert events and "game: restarting (state 22)" in data, log
                assert [int(n) for _, n in events] == list(range(1, len(events)+1)), log
                for interval in data.split("coop: boss death ")[1:-1]:
                    assert interval.count("game: restarting (state 22)") == 1, log
                deaths[side] = [source for source, _ in events]
                print(side, deaths[side], flush=True)
            elif case == "guest" and side == first:
                assert int(match[1]) > 1500, log
                wait, play = data.split("coop: boss waiting")[1].split("coop: boss released")
                samples = re.findall(r"the player at (\([^)]+\))", wait)
                assert len(samples) > 5 and len(set(samples[3:])) == 1, log
                assert "watch: frame" in play, log
        if case in ("robot", "retry"):
            if case == "robot":
                assert volleys["host"] == volleys["guest"], work
            delays = [abs(a-b) for a,b in zip(launches["host"], launches["guest"])]
            print("move differences in seconds", [round(d, 3) for d in delays], flush=True)
            assert max(delays) < .35, work
        if case == "arena":
            assert launches["host"] == launches["guest"], work
            common = volleys["host"].keys() & volleys["guest"].keys()
            assert len(common) >= 5, work
            for n in common:
                assert volleys["host"][n] == volleys["guest"][n], (work, n)
            print(len(common), "matching trajectories", flush=True)
        if case == "bombs":
            assert len(volleys["host"]) >= 3 and volleys["host"] == volleys["guest"], work
            print("bombs", volleys["host"], flush=True)
        if case == "rescue":
            assert rescued, work
            print("rescues without life loss", rescued, flush=True)
        if case == "death":
            pairs = list(zip(deaths["guest"], deaths["host"]))
            assert all("local" in pair for pair in pairs), work
            assert any("parceiro" in pair for pair in pairs), work
    finally:
        for proc, _ in jobs.values():
            if proc.poll() is None:
                proc.terminate()
                proc.wait()
        if portable:
            portable.cleanup()
    print("PASS", "rescue-guest" if guest_down else case, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("iso", type=Path)
    parser.add_argument("--exe", type=Path, default=ROOT / "build/native/cmake/CrashTwinsanity.exe")
    parser.add_argument("--case", choices=["pause", "robot", "retry", "mecha", "arena", "bombs", "shared", "host", "guest", "circle", "disconnect", "rescue", "rescue-guest", "death", "outside", "finish", "finish-loss"], default="guest")
    args = parser.parse_args()
    run(args.exe.resolve(), args.iso.resolve(), args.case)
