"""Two local Windows games: pickup, throw, Humiliskate and idle Cortex."""
import argparse
import os
from pathlib import Path
import secrets
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def run(exe, iso, case):
    work = Path(tempfile.mkdtemp(prefix="coop-cortex-"))
    print(case, work, flush=True)
    room = secrets.token_hex(16)
    board = case == "board"
    jobs = []
    try:
        for side in ("host", "guest"):
            home = work / side
            home.mkdir()
            env = {k:v for k,v in os.environ.items() if not k.startswith(("TWIN_", "CTCOOP_"))}
            env.update(APPDATA=str(home), HOME=str(home), CTCOOP_ROOM=room,
                       CTCOOP_PEER="127.0.0.1", TWINSANITY_AUDIO="off",
                       TWIN_SWEEP_LEVEL=r"Levels\Ice\SlipSlide\l05start" if board else r"Levels\Earth\Cavern\tunnel01",
                       TWIN_SWEEP_TIMEOUT="65", TWIN_SWEEP_SECONDS="58" if board else "9",
                       TWIN_SCALE="1", TWIN_PAD_SCRIPT_TIME="1")
            if side=="guest":
                env["CTCOOP_GUEST"]="1"
            if board:
                env["TWIN_HOP"]="wait.4,fly:-83:99:-157.6:18"
                env["TWIN_PAD_SCRIPT"]="0.9-3:cross;3.2-4.8:cross"
            else:
                env["TWIN_SWEEP_IDLE"]="1"
                if case!="idle":
                    env["TWIN_HOP"]="wait.35,fly:43.9:41.2:-84:12"
                    env["TWIN_PAD_SCRIPT"]="0.32-0.65:square;0.85-1.15:square;1.5-1.8:square;" + (
                        "2.6-2.85:cross;2.75-3.12:circle" if side=="host" else
                        "4.3-4.7:square;4.45-4.65:circle")
            log=home/"log.txt"
            with log.open("wb") as output:
                p=subprocess.Popen([str(exe),"--headless","--quiet-stubs","--snapshots",str(home),"--iso",str(iso)],
                    env=env,cwd=home,stdout=output,stderr=subprocess.STDOUT,creationflags=subprocess.CREATE_NO_WINDOW)
                jobs.append((p,log))
        for p,log in jobs:
            code=p.wait(timeout=150)
            data=log.read_text(errors="replace")
            assert code==0 and "coop: drew partner at" in data, log
            for token in ("coop: captured paired Cortex","coop: drew paired Cortex=1"):
                assert (token in data)==(case!="idle"), (log,token)
            if case=="throw":
                assert "coop: drew paired Cortex=0" in data, log
    finally:
        for p,_ in jobs:
            if p.poll() is None:
                p.terminate()
                p.wait()
    print("PASS",case,flush=True)


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("iso",type=Path)
    parser.add_argument("--exe",type=Path,default=ROOT/"build/native/cmake/CrashTwinsanity.exe")
    parser.add_argument("--case",choices=["throw","board","idle","all"],default="all")
    args=parser.parse_args()
    for case in (["throw","board","idle"] if args.case=="all" else [args.case]):
        run(args.exe.resolve(strict=True),args.iso.resolve(strict=True),case)
