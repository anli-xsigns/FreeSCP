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

    async def launch(phase):
        env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root), FREESCP_KEYCHAIN="off",
                   FREESCP_LANGUAGE="test", WINSCP_UITEST="recover-test|" + phase, WINSCP_QUERY_ANSWER="Connect Once",
                   SSH_AUTH_SOCK="", TEST_PORT=str(server.get_port()))
        proc = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
        try:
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
        await launch("save")
        assert len(json.loads(queue.read_bytes())[1]) == 3
        jobs = queue.read_bytes()
        damaged = jobs.replace(b"/one", b"/eno")
        assert damaged != jobs
        queue.write_bytes(damaged)
        await launch("corrupt")
        assert queue.read_bytes() == damaged
        queue.write_bytes(jobs)
        (root / "one").write_bytes(b"changed")
        await launch("local")
        assert list((root / "out").iterdir()) == [root / "out/two"]
        await launch("empty")
        await launch("exit-save")
        assert len(json.loads(queue.read_bytes())[1]) == 1
        await launch("exit-restore")
        assert (root / "out/three").read_bytes() == b"three"
        await launch("exit-wait")
        await launch("exit-fail")
        await launch("exit-upload")
        assert len(json.loads(queue.read_bytes())[1]) == 1
        await launch("restart")
        assert (remote / "payload").read_bytes() == payload
        (remote / "payload").unlink()
        await launch("empty")
        # A restart preserves the unverified partial. Don't mistake it for
        # the first write of the next, independent crash test.
        old = remote / "payload.filepart"
        if old.exists():
            old.rename(remote / "previous.filepart")
        await launch("kill")
        saved = queue.read_bytes()
        assert not queue.stat().st_mode & 0o077
        for secret in (b"do-not-store", b"Fixture", b"127.0.0.1", b"ssh://", b"PRIVATE KEY"):
            assert secret not in saved
        await launch("replace")
        assert not (remote / "payload").exists()
        queue.write_bytes(saved)
        (remote / "payload").write_bytes(b"existing")
        await launch("conflict")
        assert (remote / "payload").read_bytes() == b"existing"
        (remote / "payload").unlink()
        queue.write_bytes(saved)
        await launch("restart")
        assert (remote / "payload").read_bytes() == payload
        await launch("empty")
        print("PASS process recovery and byte comparison")
    finally:
        server.close()
        await server.wait_closed()


with tempfile.TemporaryDirectory() as temp:
    asyncio.run(run(Path(temp).resolve()))
