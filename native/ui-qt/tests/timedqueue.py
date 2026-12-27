"""Process-level queue recovery with a private home and an ephemeral SFTP server."""
import asyncio
import json
import os
from pathlib import Path
import sys
import tempfile
import asyncssh


async def run(root):
    (root / ".sync-test").touch()
    # CLI and GUI test harnesses normally isolate their INI stores from each other.
    (root/"settings").mkdir()
    (root/"WinSCP-native-port-test").mkdir()
    (root/"settings/WinSCP-native-port-test").symlink_to(root/"WinSCP-native-port-test",target_is_directory=True)
    remote = root / "remote"
    remote.mkdir()
    (root / "out").mkdir()
    for name in ("one", "two", "three", "four", "five"):
        (root / name).write_bytes(name.encode())
    class Login(asyncssh.SSHServer):
        def password_auth_supported(self):
            return True

        def validate_password(self, username, password):
            return username == "Fixture" and password == "do-not-store"

    opens=[]
    class Monitor(asyncssh.SFTPServer):
        def open(self,path,pflags,attrs):
            opens.append(path)
            return super().open(path,pflags,attrs)

    server = await asyncssh.create_server(Login, "127.0.0.1", 0,
        server_host_keys=[asyncssh.generate_private_key("ssh-ed25519")],
        sftp_factory=lambda chan: Monitor(chan, chroot=os.fsencode(remote)))

    async def launch(phase):
        env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root), FREESCP_KEYCHAIN="off",
                   FREESCP_LANGUAGE="test", WINSCP_UITEST="recover-test|" + phase, WINSCP_QUERY_ANSWER="Connect Once",
                   SSH_AUTH_SOCK="", TEST_PORT=str(server.get_port()))
        proc = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
        try:
            assert await asyncio.wait_for(proc.wait(), 20)==0, phase
        finally:
            if proc.returncode is None:
                proc.kill()
                await proc.wait()

    def tick(offset):
        import subprocess
        env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),
                 QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),FREESCP_KEYCHAIN="off",
                 FREESCP_LANGUAGE="test",TEST_SLOT=str(1999999980+offset))
        subprocess.run([sys.argv[1],"--schedule-tick","--json"],env=env,check=True,timeout=10)

    try:
        out=root/"out/one"
        if case.startswith("agent"):
            await launch("timed-"+case)
            tick(299)
            assert not out.exists()
            if case=="agent-change":
                (root/"one").write_bytes(b"changed")
            if case=="agent-conflict":
                out.write_bytes(b"keep")
            tick(300)
            if case=="agent":
                assert out.read_bytes()==b"one"
                out.unlink()
                tick(400)
                assert not out.exists()
            elif case=="agent-conflict":
                assert out.read_bytes()==b"keep"
            else:
                assert not out.exists()
        elif case=="restore":
            await launch("timed-save")
            await launch("timed-restore")
            assert out.read_bytes()==b"one"
        else:
            await launch("timed-"+case)
            if case=="server":
                assert (remote/"one").read_bytes()==b"one" and len(opens)==1,opens
            elif case=="remove":
                assert not out.exists()
            else:
                assert out.read_bytes()==b"one"
        print("PASS",case,flush=True)
    finally:
        server.close()
        await server.wait_closed()

for case in ("local","server","now","remove","restore","agent","agent-pause","agent-conflict","agent-change","agent-lock"):
    with tempfile.TemporaryDirectory() as tmp:
        asyncio.run(run(Path(tmp).resolve()))
