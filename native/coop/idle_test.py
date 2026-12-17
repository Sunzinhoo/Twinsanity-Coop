"""Idle beach regression. A local test partner mirrors a pose with timed gaps."""
import hmac
import math
import os
from pathlib import Path
import re
import secrets
import socket
import struct
import subprocess
import sys
import tempfile
import time

from smoke import EXE, ROOT


def main():
    motion = "--motion" in sys.argv
    home = Path(tempfile.mkdtemp(prefix="idle-", dir=ROOT / "build"))
    print(home, flush=True)
    key = secrets.token_hex(16)
    env = dict(os.environ, APPDATA=str(home), HOME=str(home), CTCOOP_ROOM=key,
               CTCOOP_PEER="127.0.0.1", TWIN_SWEEP_LEVEL=r"Levels\Earth\Hub\Beach",
               TWIN_SWEEP_SECONDS="16", TWIN_SWEEP_IDLE="1", TWIN_SCALE="1", TWINSANITY_AUDIO="off")
    for var in ("CTCOOP_GUEST", "CTCOOP_RADMIN_IP", "CTCOOP_HOST_CHANNEL", "TWIN_PAD_SCRIPT", "TWIN_HOP"):
        env.pop(var, None)
    log = home / "test.txt"
    iso = Path(sys.argv[1]).resolve(strict=True)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as peer, log.open("wb") as out:
        peer.bind(("127.0.0.1", 52569))
        peer.settimeout(.2)
        game = subprocess.Popen([str(EXE), "--headless", "--quiet-stubs", "--snapshots", str(home),
                                 "--iso", str(iso)], cwd=ROOT, env=env, stdout=out, stderr=subprocess.STDOUT,
                                creationflags=subprocess.CREATE_NO_WINDOW)
        start = None
        deadline = time.monotonic() + 120
        try:
            while game.poll() is None:
                if time.monotonic() > deadline:
                    raise TimeoutError("idle beach")
                try:
                    packet, addr = peer.recvfrom(2048)
                except socket.timeout:
                    continue
                if addr != ("127.0.0.1", 52568) or len(packet) != 1152:
                    continue
                data = bytearray(packet[32:])
                count, part = struct.unpack_from("<II", data, 24)
                if not count:
                    continue
                start = start or time.monotonic()
                t = time.monotonic() - start
                x = 5.6
                if motion:
                    # Simulate a slower partner. Return every other complete
                    # pose with consecutive IDs and a moving root on the beach.
                    seq, = struct.unpack_from("<I", data, 8)
                    if seq % 2:
                        continue
                    struct.pack_into("<I", data, 8, seq // 2)
                    x += .35 * math.sin(t * 3)
                elif (1 < t < 3.3 and part == 1) or 10 < t < 13.6:
                    # One missing fragment per pose, then a total dropout.
                    continue
                elif 4 < t < 5.3 or 6 < t < 9.4:
                    if part:
                        continue
                    struct.pack_into("<I", data, 24, 0)
                    if t > 6:
                        struct.pack_into("<III", data, 12, 0, 0, 0xfffffffe)
                struct.pack_into("<f", data, 80, x)
                struct.pack_into("<f", data, 88, -41.4)
                peer.sendto(hmac.digest(key.encode(), data, "sha256") + data, addr)
        finally:
            if game.poll() is None:
                game.kill()
                game.wait()
    assert game.returncode == 0
    text = log.read_text(errors="replace")
    path, = (EXE.parent / "Logs").glob(f"*-Host-{game.pid}.log")
    report = path.read_text()
    assert key not in report and "127.0.0.1" not in report
    if motion:
        samples = re.findall(r"poses aplicadas=([\d.]+)/s desenhos=([\d.]+)/s interpolados=([\d.]+)/s", report)
        assert "coop: pose expired" not in text
        assert any(float(drawn) > float(received)*1.5 and float(blended) > float(drawn)*.60
                   for received, drawn, blended in samples), samples
        print("PASS: motion (poses, draws, interpolated per second)", samples)
        return
    ages = [int(x) for x in re.findall(r"drew buffered pose age=(\d+)", text)]
    assert ages and 2100 <= max(ages) <= 3000
    assert text.count("coop: pose expired") == 1
    assert "coop: drew partner" in text.split("coop: pose expired")[-1]
    for reason in ("Atraso na rede", "Parceiro sem pose", "Parceiro em pausa", "Sem dados UDP completos"):
        assert reason in report, reason
    print("PASS: idle, partial loss, empty poses, pause, timeout and recovery", path.name)


if __name__ == "__main__":
    main()
