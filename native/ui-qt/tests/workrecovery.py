"""Process-level queue recovery with a private home and an ephemeral SFTP server."""
import asyncio
import json
import os
from pathlib import Path
import sys
import tempfile
import asyncssh


async def run(root, case):
    (root / ".sync-test").touch()
    remote = root / "remote"
    remote.mkdir()
    (root / "out").mkdir()
    for name in ("one", "two", "three", "four", "five"):
        (root / name).write_bytes(name.encode())
    payload = os.urandom(2 * 1024 * 1024)
    (root / "payload").write_bytes(payload)
    queue = root / "state/queue-v1.json"

    class Login(asyncssh.SSHServer):
        def password_auth_supported(self):
            return True

        def validate_password(self, username, password):
            return username == "Fixture" and password == "do-not-store"

    server = await asyncssh.create_server(Login, "127.0.0.1", 0,
        server_host_keys=[asyncssh.generate_private_key("ssh-ed25519")],
        sftp_factory=lambda chan: asyncssh.SFTPServer(chan, chroot=os.fsencode(remote)))

    key=os.urandom(32).hex()
    async def launch(phase):
        env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root), FREESCP_KEYCHAIN="off",
                   FREESCP_LANGUAGE="test", WINSCP_UITEST="recover-test|" + phase, WINSCP_QUERY_ANSWER="Connect Once",
                   SSH_AUTH_SOCK="", TEST_PORT=str(server.get_port()))
        env.update(RECOVERY_FIXTURE=phase,DRAFT_TEST_KEY=key,DASH_SHOT=os.getenv("DASH_SHOT",""))
        proc = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
        try:
            if phase in ("seed","interrupt"):
                marker=root/"terminate" if phase=="seed" else root/"state/prompt"
                for _ in range(500):
                    if marker.exists():
                        proc.kill()
                        await proc.wait()
                        return
                    assert proc.returncode is None
                    await asyncio.sleep(.02)
                raise AssertionError("no crash marker")
            if phase == "kill":
                part = remote / "payload.filepart"
                for _ in range(500):
                    if part.exists() and part.stat().st_size > 0:
                        proc.kill()
                        await proc.wait()
                        assert 0 < part.stat().st_size < len(payload)
                        return
                    assert proc.returncode is None
                    await asyncio.sleep(.02)
                raise AssertionError("no partial file")
            assert await asyncio.wait_for(proc.wait(), 25) == 0, phase
        finally:
            if proc.returncode is None:
                proc.kill()
                await proc.wait()

    try:
        await launch("kill" if case=="transfer" else "seed")
        assert (root/"one").read_bytes()==b"one"
        if case=="selected":
            assert len(json.loads(queue.read_bytes())[1])==2
            await launch("interrupt")
        if case=="damaged":
            (root/"state/workspace-tabs.json").write_bytes(b"[")
        await launch(case)
        if case=="empty":
            assert not json.loads(queue.read_bytes())[1]
            await launch("normal")
        if case=="transfer":
            assert not (remote/"payload").exists()
        print("PASS",case,flush=True)
    finally:
        server.close()
        await server.wait_closed()

for case in ("selected","empty","transfer","damaged"):
    with tempfile.TemporaryDirectory() as tmp:
        asyncio.run(run(Path(tmp).resolve(),case))
