"""Exercise the actual application entry point without a graphical session."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

production, test = map(os.path.abspath, sys.argv[1:])
with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    (root / ".sync-test").touch()
    env = dict(HOME=directory, CFFIXED_USER_HOME=directory, XDG_CONFIG_HOME=directory,
               PATH=os.environ["PATH"], SYNC_ROOT=directory, WINSCP_SETTINGS_ORG="CliTest",
               FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen")
    marker = "secret-marker-8249"
    uid = "d1d4ae26-9f1c-4827-b316-cb5ca71794a0"
    store = root / "CliTest/WinSCP.ini"
    store.parent.mkdir()
    store.write_text("[sites]\n" + "\n".join([
        "Test\\host=sample.invalid", "Test\\siteId=" + uid, "Test\\pass=" + marker,
        "Other\\host=example.invalid", "OTHER\\host=example.invalid",
        "Vault\\host=test.invalid", "Vault\\proxyPass=keychain:",
        "Locked\\host=test.invalid", "Locked\\tunnelPass=enc:" + marker,
        "Bad\\port=0", "Bad\\host=test.invalid", "-dash\\host=test.invalid",
    ]) + "\n", encoding="utf-8")
    before = store.read_bytes()

    def run(args, code, status, executable=test):
        outputs = []
        for language in ("en_US", "de_DE"):
            result = subprocess.run([executable, *args, "--json"], env=dict(env, FREESCP_LANGUAGE=language),
                                    capture_output=True, timeout=8)
            assert result.returncode == code, (status, result.returncode, result.stderr[:160])
            assert marker.encode() not in result.stdout + result.stderr
            body = json.loads(result.stdout)
            assert (body["schema"], body["status"], body["code"]) == (1, status, code), body
            outputs.append(result.stdout)
        assert outputs[0] == outputs[1]
        return body

    assert run(["--version"], 0, "version", production)["version"]
    assert "--check-profile" in run(["--help"], 0, "help", production)["usage"]
    for options in (["--unknown"], ["--version", "--bad"], ["--password", marker],
                    ["--check-profile"], ["--check-profile", "--version"], ["-platform", "invalid"]):
        run(options, 2, "usage", production)
    for name, code, status in (("test", 0, "ready"), ("name:-dash", 0, "ready"),
                               ("id:" + uid, 0, "ready"), ("other", 4, "ambiguous"),
                               ("unknown", 3, "missing"), ("Bad", 6, "invalid"),
                               ("id:invalid", 2, "usage"), ("Vault", 5, "locked"), ("Locked", 5, "locked")):
        run(["--check-profile", name], code, status)
    assert store.read_bytes() == before
    for lock in ("locked=true", "masterVerifier=" + marker):
        store.write_bytes(before + ("\n[security]\n" + lock + "\n").encode())
        run(["--check-profile", "Test"], 5, "locked")
    for f in root.rglob("*"):
        if f.is_file() and f != store:
            assert marker.encode() not in f.read_bytes()
    print("PASS headless CLI, stable JSON, strict arguments, profile resolution, locks, no secret output")
