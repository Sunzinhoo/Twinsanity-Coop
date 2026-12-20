"""Run two isolated copies with the port's scripted beach test. No user saves or external network."""
from pathlib import Path
from collections import Counter
import os
import re
import secrets
import subprocess
import sys
import tempfile
import wave

ROOT = Path(__file__).resolve().parents[2]
EXE = ROOT / "build/native/cmake/CrashTwinsanity.exe"


def check_steps(side, data, other, terrain):
    pattern = r"step type=(\d+) event=(\d+) x=([-\d.]+) z=([-\d.]+)"
    local = re.findall("coop: local " + pattern, other)
    remote = re.findall("coop: partner " + pattern, data)
    assert len(local) >= 4 and len(remote) == len(local), (side, local, remote)
    received = {n: (kind, x, z) for kind, n, x, z in remote}
    assert len(received) == len(remote)
    for kind, serial, x, z in local:
        floor, rx, rz = received[serial]
        assert floor == kind and abs(float(x)-float(rx)) < .01 and abs(float(z)-float(rz)) < .01
    sand = [n for kind, n, _, _ in local if kind == "10"]
    puffs = re.findall(r"coop: sand event=(\d+) emitter=(-?\d+)", data)
    assert Counter(sand) == Counter(n for n, _ in puffs) and all(int(e) >= 0 for _, e in puffs)
    if terrain == "grass":
        assert not sand and "coop: partner sound 0x6d " in data
    else:
        assert sand and "coop: partner sound 0x69 " in data
    print(f"{side}: {len(remote)} verified steps, {len(sand)} sand puffs")


def check_audio(folder, slides=False, terrain=None):
    logs = [(folder / side / "log.txt").read_text(errors="replace") for side in ("host", "guest")]
    for side, data, other in (("host", *logs), ("guest", *reversed(logs))):
        sent = re.findall(r"coop: local sound (\w+) event=(\d+)", other)
        heard = re.findall(r"coop: partner sound (\w+) event=(\d+) voice=(-?\d+)", data)
        if terrain:
            check_steps(side, data, other, terrain)
        elif slides:
            # Each game slides twice. A standing crouch must not trigger another slide.
            assert [sound for sound, _ in sent].count("0x8b") == 2, (side, sent)
            assert data.count("sound check: play 0x8b on voice ") == 4, side
        else:
            ids = {sound for sound, _ in sent}
            assert {"0x89", "0x8e"} <= ids and ids & {"0x85", "0x86"}, (side, sent)
        assert Counter(sent) == Counter((s, n) for s, n, _ in heard), (side, sent, heard)
        assert len(set(sent)) == len(sent)
        # Confirm that the mixer actually rendered samples for the allocated voices.
        for sound, serial, voice in heard:
            after = data.split(f"coop: partner sound {sound} event={serial} voice={voice}", 1)[1]
            assert int(voice) >= 0 and re.search(
                rf"sound check: {sound} on voice {voice} sounded [1-9]\d* samples, peak [1-9]", after
            ), (side, sound, serial, voice)
        wav = folder / side / "mix.wav"
        with wave.open(str(wav), "rb") as mix:
            assert mix.getnchannels() == 2 and mix.getsampwidth() == 2
        # Headless sweep can exit before WavWriter finalizes the data length.
        pcm = wav.read_bytes().split(b"data", 1)[1][4:]
        assert len(pcm) > 48000 * 4 and any(pcm)
        print(f"{side}: {len(heard)} partner effects rendered once each")


def check_crates(folder):
    def events(side):
        log = (folder / side / "log.txt").read_text(errors="replace")
        found = re.findall(r"coop: crate (\w+) (\d+ [-\d/]+) (\d+) ms", log)
        for action, key, elapsed in found:
            if action == "voltou":
                assert 6000 <= int(elapsed) < 6250, (side, key, elapsed)
        return [(action, key) for action, key, _ in found]

    host, guest = events("host"), events("guest")
    h = [k for a, k in host if a == "local"]
    g = [k for a, k in guest if a == "local"]
    assert len(h) == len(g) == 2 and len(set(h + g)) == 3 and h[0] == g[1], (host, guest)
    for events_seen, expected in ((host, g[:1]), (guest, h)):
        for action in ("parceiro", "voltou"):
            assert [key for act, key in events_seen if act == action] == expected, events_seen
    assert guest.index(("voltou", h[0])) < guest.index(("local", h[0]))
    print("PASS: both directions, independent six-second respawns, guest broke restored crate, no echo")


LIGHT_TNT = "wait3,fly:25.3:15:7.7:1000,fly:29.4:15:8.4:1000"
LAND_ON_LOG = ("wait1,fly:28.5:12.5:7.7:1000,wait6,fly:25.19:15:18:1000,"
               "wait1,fly:25.19:15:21:1000,wait1,fly:25.19:14:26:1000")
PRESS = "wait3,fly:22.8:39.5:3.3:1000,wait2,fly:20:37:2:1000"
CROSS = ("wait1,fly:20.2:38:1.8:1000,wait5,fly:19.5:39:9.0:1000,"
         "wait1,fly:19.5:39:11.0:1000,wait1,fly:20:38:2:1000")
# After HighPath's opening cutscene, leave the TNT well before it explodes.
CHAIN = "wait11,fly:5.375:0:45.375:1000,wait1,fly:3:-2:35:1000"
OBSERVE = "wait1,fly:3:-2:35:1000"
BURSTS = {
    "--detonator": (CROSS, PRESS),
    "--detonator-host": (PRESS, CROSS),
    "--chain": (OBSERVE, CHAIN),
    "--chain-host": (CHAIN, OBSERVE),
    "--bridge": (LAND_ON_LOG, LIGHT_TNT),
    "--bridge-host": (LIGHT_TNT, LAND_ON_LOG),
    "--wood": ("wait4,fly:-28.6:2.6:5.6:1000", "wait1,fly:-28.6:0.5:7.6:1000,wait9,fly:-28.6:2.6:5.6:1000"),
    "--nitro": ("wait3,fly:-26.4:2.5:-11.6:1000", "wait1,fly:-27.8:0.4:-11.6:1000"),
    "--tnt": ("wait2,fly:25.3:15:7.7:1000", "wait3,fly:26.6:12.5:7.7:1000"),
    "--tnt-far": ("wait3,fly:25.3:15:7.7:1000", "wait1,fly:28.5:12.5:7.7:1000"),
    "--tnt-both": ("wait2,fly:25.3:15:7.7:1000", "wait3,fly:25.3:15:7.7:1000"),
}


def check_burst(folder, case):
    if case.startswith(("--detonator", "--chain")):
        sender, receiver = ("host", "guest") if case.endswith("-host") else ("guest", "host")
        source, remote = [(folder / side / "log.txt").read_text(errors="replace") for side in (sender, receiver)]
        detonator = case.startswith("--detonator")
        total = 3 if detonator else 6
        placed = re.findall(r"coop: crate local 4 ([-\d/]+) ", source)
        received = re.findall(r"coop: crate parceiro 4 ([-\d/]+) ", remote)
        restored = re.findall(r"coop: crate voltou 4 ([-\d/]+) (\d+) ms", remote)
        assert len(set(placed)) == len(placed) == total, placed
        assert Counter(placed) == Counter(received) == Counter(p for p, _ in restored), (placed, received, restored)
        assert all(6000 <= int(t) < 6250 for _, t in restored)
        assert "coop: crate local 4 " not in remote and "coop: crate parceiro 4 " not in source
        assert remote.count("coop: blast 4 emitters=3") == total and "sem-animacao" not in remote
        if detonator:
            assert source.count("coop: crate detonador-local 802 ") == 1
            assert remote.count("coop: crate detonador-parceiro 802 ") == 1
            assert remote.count("coop: crate voltou 802 ") == 1
            assert "TRAINING_FALLING_LOG1" in remote
            height = re.findall(r"hop: the player flying from \(19\.5, ([-\d.]+), (?:9|11)\.0\)", remote)
            assert len(height) == 2 and all(36 < float(y) < 37 for y in height), height
        else:
            assert remote.count("coop: crate parceiro 5 43/-23/363 ") == 1
            assert remote.count("coop: crate voltou 5 43/-23/363 ") == 1
        print(f"PASS: {case} on {receiver}, {total} linked Nitros restored without echo")
        return
    if case in ("--bridge", "--bridge-host"):
        side = "host" if case == "--bridge" else "guest"
        log = (folder / side / "log.txt").read_text(errors="replace")
        steps = re.findall(r"coop: scenery step=(\d+) object=.*?TRAINING_FALLING_LOG4", log)
        assert steps == ["1", "2"], steps
        assert log.count("coop: blast 5 emitters=3 hp=2/2") == 1
        assert "coop: crate voltou 5 " in log
        # After landing on the log, the next hop begins at y=12.1. Without
        # the scenery contact the same player falls to the beach at y=0.
        landings = re.findall(r"hop: the player flying from \(25\.2, ([\d.-]+), (?:18|21)\.0\)", log)
        assert len(landings) == 2 and all(11.8 < float(y) < 12.6 for y in landings), landings
        print("PASS: bridge collision on", side, "at heights", landings)
        return
    guest = (folder / "guest/log.txt").read_text(errors="replace")
    kind = 3 if case == "--wood" else 4 if case == "--nitro" else 5
    assert guest.count(f"coop: crate parceiro {kind} ") == 1
    assert "sem-animacao" not in guest
    if case != "--tnt-both":
        assert f"coop: drew burst {kind} " in guest
    if kind == 5:
        assert re.findall(r"coop: crate TNT-(\d)", guest) == ["3", "2", "1"]
        assert "coop: crate contagem-local" not in guest
    if kind == 3:
        assert guest.index("coop: crate voltou 3 ") < guest.index("coop: crate local 3 ")
        assert "coop: blast " not in guest
    else:
        hits = re.findall(rf"coop: blast {kind} emitters=3 hp=(\d+)/(\d+)", guest)
        assert len(hits) == 1, hits
        before, after = map(int, hits[0])
        if case == "--tnt-far":
            assert before == after and "coop: crate voltou 5 " in guest
        else:
            assert before > after, hits
    print("PASS: remote crate", case)


# Level, seconds, actor route, observer route and actor input, in game seconds.
INTERACTIONS = {
    "nitro-switch": ("cortthro", 8, "escape,fly:17.74:35.2:9.11:1000", "escape,fly:18:34:6:1000", ""),
    "crystals": ("tunnel01", 13, "wait2,cryscave,fly:-24.41:15.5:30.75:1000,fly:9.77:7.5:42.8:1000,"
                 "fly:-18.32:0.2:38.5:1000", "wait1.9,cryscave,fly:-24.41:18:34:1000,fly:9.77:9:46:1000", ""),
    "plant": ("HighPath", 17, "wait11,fly:1.30:-3.5:31.3:1000", "wait11,fly:3.5:-3.5:30:1000",
              "10.6-11.4:square;11.7-12:square;13-13.7:square"),
    "lever": ("HubB", 12, "wait2,fly:21.6:38:3.3:1000", "wait1,fly:20.2:38:1.8:1000", "3.7-4.2:square;5.2-5.6:square"),
    "worm": ("HubB", 14, "wait.95,fly:9.8:1:-22.55:1000,wait1.38,fly:7.88:3:-22.55:1000",
             "wait1,fly:8.05:1:-25.5:1000", "4.1-4.3:cross;4.45-4.75:circle"),
    "boing": ("Beach", 11, "wait2,fly:14.64:8.5:6.55:1000,wait3,fly:16:7:6.55:1000",
              "wait1,fly:16:7:6.55:1000", ""),
}


def check_interaction(folder, case, actor):
    source, remote = [(folder / side / "log.txt").read_text(errors="replace")
                      for side in (actor, "guest" if actor == "host" else "host")]
    if case == "nitro-switch":
        for log, role in ((source, "local"), (remote, "parceiro")):
            assert re.findall(r"coop: crate interruptor-(\w+)", log) == [role]
            # The wave reaches a second switch. Both end in their metallic slot.
            assert re.findall(r"coop: nitro switch slot=(\d+)", log) == ["2", "6", "2", "6"]
            assert log.count("sound check: play 0x13d ") == 1
            assert log.count("sound check: play 0x16 ") == 16
            assert "coop: crate parceiro 4 " not in log
    elif case == "crystals":
        notes = []
        for log, role in ((source, "local"), (remote, "parceiro")):
            hits = re.findall(r"coop: crate cristal-(\w+) \d+ ([-\d/]+)", log)
            assert hits == [(role, key) for key in ("-195/112/238", "78/49/334", "-147/-12/299")], hits
            pitches = re.findall(r"sound check: play 0x22e .*?scale ([\d.]+)", log)
            assert pitches in (["0.900", "1.000", "1.100"], ["1.000", "1.100"]), pitches
            notes.append(pitches)
            assert len(re.findall(r"0x22e on voice \d+ sounded [1-9]\d* samples, peak [1-9]", log)) == len(pitches)
            assert log.count("sound check: play 0x2ef ") == log.count("sound check: play 0x2f1 ") == 1
        assert notes[0] == notes[1], notes
    elif case == "boing":
        sent = re.findall(r"coop: local sound (0x308|0x27) event=(\d+)", source)
        played = re.findall(r"coop: partner sound (0x308|0x27) event=(\d+) voice=(-?\d+)", remote)
        assert {s for s, _ in sent} == {"0x308", "0x27"}
        assert Counter(sent) == Counter((s, n) for s, n, _ in played)
        for sound, serial, voice in played:
            after = remote.split(f"coop: partner sound {sound} event={serial} voice={voice}", 1)[1]
            assert int(voice) >= 0 and re.search(
                rf"sound check: {sound} on voice {voice} sounded [1-9]\d* samples, peak [1-9]", after)
    else:
        events = {"plant": ["planta"], "worm": ["lagarta"], "lever": ["giro", "detonador"]}[case]
        for log, role in ((source, "local"), (remote, "parceiro")):
            actual = re.findall(r"coop: crate (planta|lagarta|giro|detonador)-(local|parceiro) ", log)
            assert actual == [(event, role) for event in events], actual
            if case == "worm":
                assert "at (13.18, 0.141, -40.36)" in log
                assert re.search(r"WORM#\w+ at \(\d+\.\d+, -[12]\.\d+, -3[0-8]\.", log)
        if case == "lever":
            assert remote.count("coop: blast 4 emitters=3") == 3
    print("PASS interaction", case, actor)


def main():
    iso = Path(sys.argv[1]).resolve(strict=True)
    interaction = next((k for k in INTERACTIONS if "--"+k in sys.argv), None)
    actor = "host" if "--as-host" in sys.argv else "guest"
    spins = "--spins" in sys.argv
    seam = "--seam" in sys.argv
    slides = "--slides" in sys.argv
    terrain = "grass" if "--grass" in sys.argv else "beach" if "--steps" in sys.argv else None
    audio = "--audio" in sys.argv or slides or terrain is not None
    crates = "--crates" in sys.argv
    burst = next((case for case in BURSTS if case in sys.argv), None)
    folder = Path(tempfile.mkdtemp(prefix="coop-", dir=ROOT / "build"))
    room = secrets.token_hex(16)
    runs = []
    print(folder, flush=True)
    for side in ("host", "guest"):
        home = folder / side
        home.mkdir()
        env = dict(os.environ, APPDATA=str(home), HOME=str(home), CTCOOP_ROOM=room, CTCOOP_PEER="127.0.0.1",
                   TWINSANITY_AUDIO="off", TWIN_SWEEP_LEVEL=r"Levels\Earth\Hub\Beach", TWIN_SWEEP_TIMEOUT="80",
                   TWIN_SWEEP_SECONDS="14", TWIN_SCALE="1", TWIN_SWEEP_IDLE="1")
        if side == "guest":
            env["CTCOOP_GUEST"] = "1"
            env["TWIN_HOP"] = "wait1,fly:5.6:0:-41.4,wait4,on:wumpa:0.3,bring:wumpa,bring:wumpa"
        else:
            env.pop("CTCOOP_GUEST", None)
            env["TWIN_DUMP_FRAMES"] = str(home) + ":250,350,450,550"
        if spins:
            env["TWIN_PAD_SCRIPT_TIME"] = "1"
            start = 2 if side == "host" else 6
            env["TWIN_PAD_SCRIPT"] = ";".join(f"{t}-{t + .15}:square" for t in range(start, start + 3))
            if side == "host":
                env["TWIN_DUMP_FRAMES"] = str(home) + ":" + ",".join(map(str, range(240, 601, 10)))
            if side == "guest":
                env["TWIN_HOP"] = "wait1,fly:5.6:0:-41.4,wait8,on:wumpa:0.3,bring:wumpa,bring:wumpa"
        if seam:
            env["TWIN_HOP"] = ("wait1,fly:-61:0:-51.2:24,wait8" if side == "host" else
                               "wait2,huba,wait6,beach,wait2")
        if audio:
            env["TWIN_SOUND_CHECK"] = "1"
            env["TWINSANITY_AUDIO_WAV"] = str(home / "mix.wav")
            env["TWIN_PAD_SCRIPT_TIME"] = "1"
            env.pop("TWIN_DUMP_FRAMES", None)
            if side == "guest":
                env["TWIN_HOP"] = "fly:5.6:0:-41.4:20"
                env["TWIN_PAD_SCRIPT"] = "7-7.2:cross;9-9.2:square;11-11.6:lx=255"
            else:
                env["TWIN_PAD_SCRIPT"] = "2-2.2:cross;4-4.2:square;5.5-6.1:lx=0"
        if terrain:
            env.pop("TWIN_HOP", None)
            if terrain == "grass":
                env["TWIN_HOP"] = "wait.5,fly:-28.6:.5:7.6:1000"
            env["TWIN_PAD_SCRIPT"] = ("1.8-2.6:lx=0;4.8-5.6:lx=255;7.8-8.6:lx=0;10.8-11.6:lx=255"
                                      if side == "host" or terrain == "grass" else
                                      "3.3-4.1:lx=255;6.3-7.1:lx=0;9.3-10.1:lx=255")
        if slides:
            # Regroup between runs so even soft steps remain within hearing range.
            env["TWIN_HOP"] = "wait6.5,fly:6.33:0:-39.6:20"
            env["TWIN_PAD_SCRIPT"] = "1-1.2:circle;1.8-2.6:lx=0;4.8-5.6:lx=255;7.8-8.6:lx=0;10.8-11.6:lx=255"
            env["TWIN_PAD_SCRIPT"] += (";2.2-2.45:circle;5.2-5.45:circle" if side == "host" else
                                       ";8.2-8.45:circle;11.2-11.45:circle")
        if crates:
            env.pop("TWIN_DUMP_FRAMES", None)
            env["TWIN_SWEEP_SECONDS"] = "20"
            first = "fly:-28.6:2.6:5.6:1000"
            if side == "host":
                env["TWIN_HOP"] = f"wait2.5,{first},wait1,fly:-31.8:2.6:9.2:1000"
            else:
                # Land once while the first crate is absent and again after it returns.
                env["TWIN_HOP"] = f"wait2.5,fly:-34:2.6:5.6:1000,wait1,{first},wait4,{first}"
        if burst:
            env.pop("TWIN_DUMP_FRAMES", None)
            env["TWIN_HOP"] = BURSTS[burst][side == "guest"]
            env["TWIN_SWEEP_SECONDS"] = "15" if burst in ("--wood", "--tnt-far") else "10"
            if burst.startswith("--bridge"):
                env["TWIN_SWEEP_SECONDS"] = "17"
            if burst.startswith("--detonator"):
                env.update(TWIN_SWEEP_LEVEL=r"Levels\Earth\Hub\HubB", TWIN_SWEEP_SECONDS="18")
            if burst.startswith("--chain"):
                env.update(TWIN_SWEEP_LEVEL=r"Levels\Earth\Hub\HighPath", TWIN_SWEEP_SECONDS="26")
        if interaction:
            level, seconds, active, observe, buttons = INTERACTIONS[interaction]
            env.pop("TWIN_DUMP_FRAMES", None)
            env.update(TWIN_SWEEP_LEVEL="Levels\\Earth\\Hub\\"+level, TWIN_SWEEP_SECONDS=str(seconds),
                       TWIN_HOP=active if side == actor else observe, TWIN_PAD_SCRIPT_TIME="1",
                       TWIN_PAD_SCRIPT=buttons if side == actor else "")
            if interaction == "worm":
                env["TWIN_WATCH"] = "earth_worm"
            if interaction in ("nitro-switch", "crystals"):
                env["TWIN_SWEEP_LEVEL"] = "Levels\\Earth\\Cavern\\" + level
            if interaction in ("boing", "nitro-switch", "crystals"):
                env.update(TWIN_SOUND_CHECK="1", TWINSANITY_AUDIO_WAV=str(home / "mix.wav"))
        log = home / "log.txt"
        with log.open("wb") as out:
            p = subprocess.Popen([str(EXE), "--headless", "--quiet-stubs", "--snapshots", str(home), "--iso", str(iso)],
                                 env=env, cwd=ROOT, stdout=out, stderr=subprocess.STDOUT,
                                 creationflags=subprocess.CREATE_NO_WINDOW)
        runs.append((side,p,log))
    ok = True
    neighbour = False
    for side,p,log in runs:
        try:
            result = p.wait(timeout=140)
        except subprocess.TimeoutExpired:
            p.kill()
            result = p.wait()
        data = log.read_text(errors="replace")
        print(side, result)
        for line in data.splitlines():
            if "coop: drew neighbour" in line:
                neighbour = True
                continue
            if "coop: drew different models" in line:
                continue
            if any(key in line for key in ("coop:", "sweep:", "fatal", "hop: the player put", "hop: no instance", "hop: Wumpa")):
                print(line)
        ok &= result == 0 and "coop: drew partner" in data
        if spins:
            local = data.count("coop: drew different models local=1 partner=0")
            remote = data.count("coop: drew different models local=0 partner=1")
            print(f"Frames with both players during spins: local={local}, partner={remote}")
            ok &= local > 0 and remote > 0 and "coop: unavailable partner model" not in data
        if side == "host" and not seam and not audio and not crates and not burst and not interaction:
            ok &= "coop: received" in data
    if seam:
        print("Drew across a visible map seam:", neighbour)
        ok &= neighbour
    if audio and ok:
        check_audio(folder, slides, terrain)
    if crates and ok:
        check_crates(folder)
    if interaction and ok:
        check_interaction(folder, interaction, actor)
    if burst and ok:
        check_burst(folder, burst)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
