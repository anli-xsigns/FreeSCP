"""Simulate login and timer dispatch in a throwaway user home."""
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import plistlib
import subprocess
import sys
import tempfile

exe = Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp).resolve()
    (root/".sync-test").touch()
    left, right = root/"left", root/"right"
    left.mkdir()
    right.mkdir()
    env = dict(HOME=str(root), CFFIXED_USER_HOME=str(root), XDG_CONFIG_HOME=str(root),
               PATH=os.environ["PATH"], QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
               WINSCP_SETTINGS_ORG="Agent", FREESCP_KEYCHAIN="off")
    prefs = root/"Agent/WinSCP.ini"
    mac = sys.platform == "darwin"
    services = root/("Library/LaunchAgents" if mac else "systemd/user")
    services.mkdir(parents=True)
    marker = services/"unrelated"
    marker.write_text("keep")

    def run(slot, action="", code=0):
        proc = subprocess.run([exe,"--schedule-tick","--json"],env=dict(env,TEST_SLOT=str(slot),
                              TEST_AGENT=action),capture_output=True,timeout=15)
        assert proc.returncode==code, (proc.returncode,proc.stderr[:200],proc.stdout[:200])
        if action=="runs":
            return json.loads(proc.stdout)["events"]
        return json.loads(proc.stdout).get("slots",0)

    now=1798300000
    (left/"first").write_text("one")
    run(now,"default")
    assert run(now+1)==0 and not list(right.iterdir())
    run(now,"enable")
    if mac:
        plist=plistlib.loads((services/"org.freescp.schedule.plist").read_bytes())
        assert plist["ProgramArguments"]==[str(exe),"--schedule-tick"]
        assert plist["StartInterval"]==30 and plist["LimitLoadToSessionType"]=="Aqua"
    else:
        assert "--schedule-tick" in (services/"freescp-schedule.service").read_text()
        assert "graphical-session.target" in (services/"freescp-schedule.timer").read_text()
    assert run(now+1)==1 and (right/"first").read_text()=="one"
    assert run(now+1)==0
    (left/"second").write_text("two")
    with ThreadPoolExecutor(2) as pool:
        assert sum(pool.map(lambda kind:run(now+61,kind),["app",""]))==1
    assert (right/"second").read_text()=="two"
    (left/"third").write_text("three")
    assert run(now+3600)==1 and run(now+3600)==0 and not (right/"third").exists()
    run(now,"pause")
    assert run(now+1)==0
    run(now,"locked")
    assert run(now+1)==1 and b"Locked" in prefs.read_bytes() and not (right/"third").exists()
    run(now,"enable")
    (right/"first").write_text("other")
    assert run(now+1)==1 and run(now+61)==0 and not (right/"third").exists()
    run(now,"enable")
    events=run(now,"runs")
    assert len(events)==5 and len({r["id"] for r in events})==5
    assert sum(r["status"]=="completed" for r in events)==2
    assert any(r["source"]=="service" and r["logs"] for r in events if r["status"]=="completed")
    (right/"first").unlink()
    run(now,"protect")
    assert run(now+1)==1 and not (right/"first").exists() and not (right/"third").exists()
    run(now,"unlock")
    print("PASS protected schedule target after rule change")
    run(now,"remove")
    assert run(now+1)==0 and list(services.iterdir())==[marker]
    assert marker.read_text()=="keep" and b"syncProfiles" in prefs.read_bytes() and b"syncRuns" in prefs.read_bytes()
    print("PASS isolated schedule dispatch, opt-in, concurrency, missed slot, pause, lock, conflict and removal")
