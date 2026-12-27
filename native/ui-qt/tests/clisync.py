"""Offscreen, disposable sync profiles. No real settings or servers."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

exe = Path(sys.argv[1]).resolve()
uid = "96fd54aa-beb0-4af4-b14b-39a86fdb537b"
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp).resolve()
    (root/".sync-test").touch()
    left, right = root/"left", root/"right"
    left.mkdir()
    right.mkdir()
    env = dict(PATH=os.environ["PATH"], HOME=str(root), CFFIXED_USER_HOME=str(root),
               XDG_CONFIG_HOME=str(root), SYNC_ROOT=str(root), WINSCP_SETTINGS_ORG="SyncCli",
               QT_QPA_PLATFORM="offscreen", FREESCP_KEYCHAIN="off")
    settings = root/"SyncCli/WinSCP.ini"
    settings.parent.mkdir()

    def profile(direction=0, delete=True):
        fields = dict(name="Pair", refs="local, local", left=left, right=right,
                      direction=direction, deleteMissing=str(delete).lower(), exclude="*.ignore")
        settings.write_text("[syncProfiles]\n" + "".join(
            f"{uid}\\{key}={value}\n" for key,value in fields.items()))

    def run(*args, code=0):
        proc = subprocess.run([exe, "--sync", "Pair", *args], cwd=root, env=env,
                              capture_output=True, timeout=15)
        assert proc.returncode == code, (code, proc.returncode, proc.stdout[:600],proc.stderr[:170])
        result = json.loads(proc.stdout)
        assert result["code"] == code
        return result

    profile()
    (left/"nested").mkdir()
    file = left/"nested/Grüße"
    file.write_bytes(b"one")
    (left/"skip.ignore").write_bytes(b"ignore")
    old = right/"old"
    old.write_bytes(b"preserve")
    def protect(action):
        subprocess.run([exe,"--schedule-tick","--json"],env=dict(env,TEST_AGENT=action),
                       capture_output=True,check=True,timeout=15)
    protect("protect")
    guarded=run()
    run("--execute",guarded["plan"],"--allow-delete",code=9)
    assert not (right/"nested").exists() and old.read_bytes()==b"preserve"
    protect("unlock")
    print("PASS protected CLI preview and denied execution across restart")
    before=settings.read_bytes()
    first = run()
    assert first["direction"]=="upload" and first["exclusions"]==["*.ignore"]
    assert first["deletes"] and any(c["action"]=="delete-right" for c in first["changes"])
    assert settings.read_bytes()==before and list(right.iterdir())==[old]
    assert run("--execute", first["plan"], code=8)["status"]=="deletion-blocked"
    assert list(right.iterdir())==[old]
    settings.write_bytes(before+b"\n[prefs]\ndeleteCount=1\n")
    assert run("--execute",run()["plan"],"--allow-delete",code=8)["status"]=="deletion-review-required"
    assert list(right.iterdir())==[old]
    settings.write_bytes(before)
    print("PASS unattended mirror threshold overrides deletion approval")
    stamp = file.stat().st_mtime_ns
    file.write_bytes(b"two")
    os.utime(file, ns=(stamp,stamp))
    assert run("--execute",first["plan"],"--allow-delete",code=12)["status"]=="stale"
    assert old.exists()
    assert run("--execute",run()["plan"],"--allow-delete")["status"]=="changed"
    assert not old.exists() and not (right/"skip.ignore").exists()
    assert (right/"nested/Grüße").read_bytes()==b"two"
    again=run()
    assert not again["changes"] and run("--execute",again["plan"])["status"]=="unchanged"
    assert b"syncRuns" in settings.read_bytes()
    profile(1,False)
    (right/"reverse").write_bytes(b"back")
    (left/"keep").write_bytes(b"safe")
    assert run("--execute",run()["plan"],"--allow-delete")["status"]=="changed"
    assert (left/"reverse").read_bytes()==b"back" and (left/"keep").exists()
    profile(2,False)
    (right/"keep").mkdir()
    assert run(code=8)["status"]=="conflict"
    (right/"keep").rmdir()
    (right/"unsafe").symlink_to(left)
    assert run(code=9)["status"]=="unreadable"
    right.rename(root/"gone")
    assert run(code=6)["status"]=="unavailable"
    assert (left/"keep").read_bytes()==b"safe"
    print("PASS preview, both directions, exclusions, stale content, deletion gates, conflicts, missing root, replay and log")
