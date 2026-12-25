"""Run inside a disposable fixture with localhost sshd and synthetic ticket caches."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

cli, user = sys.argv[1:]
root = Path.cwd()
server = root / "ssh.log"
assert (root / "krb5.conf").is_file()
assert server.is_file()

def check(name, cache, proto="sftp", cancel=False):
    with tempfile.TemporaryDirectory() as home:
        before = server.stat().st_size
        env = dict(HOME=home, PATH="/usr/bin:/bin", KRB5_CONFIG=str(root / "krb5.conf"),
                   KRB5CCNAME="FILE:" + str(root / cache), WINSCP_SESSIONLOG="1")
        if cancel:
            env["WINSCP_QUERY_ANSWER"] = "Cancel"
        run = subprocess.run([cli, "host=localhost", "port=10222", "user=" + user,
                              "proto=" + proto, "kerberos=1", "key=/nonexistent/test-key",
                              "pass=unused-test-password", "agent=1", "forward=1", "--", "ls"],
                             env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=20)
        events = server.read_bytes()[before:]
        ok = cache == "cc2h" and not cancel
        assert run.returncode == (0 if ok else 1), run.stdout[:500]
        assert events.count(b"Accepted gssapi-with-mic") == int(ok), events[-500:]
        assert events.count(b"Connection from") == 1, events[-500:]
        assert b"Failed password" not in events and b"Accepted password" not in events
        assert b"Accepted publickey" not in events and b"delegated credentials" not in events
        if cancel:
            assert b"Cancel" in run.stdout and b"Postponed gssapi" not in events
        elif not ok:
            assert b"Kerberos" in run.stdout
        assert b"unused-test-password" not in run.stdout
        assert not list(Path(home).rglob("freescp-session.log"))
        print("PASS", name, flush=True)

check("cancel host verification", "cc2h", cancel=True)
check("missing ticket", "missing")
check("expired ticket", "cc2s")
check("SFTP gssapi-with-mic", "cc2h")
check("SCP gssapi-with-mic", "cc2h", "scp")
