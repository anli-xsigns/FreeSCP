"""Exercise the same Qt tab fixture with temporary SFTP identities (requirements-sync.txt)."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
import asyncssh


async def run(root):
    fast = asyncio.Event()

    class Login(asyncssh.SSHServer):
        def password_auth_supported(self):
            return True

        async def validate_password(self, username, password):
            if username == "Slow":
                await asyncio.wait_for(fast.wait(), 8)
                await asyncio.sleep(1)
            if username == "Cancel":
                await asyncio.sleep(2)
            if password != "test-" + username:
                return False
            if username == "Fast":
                fast.set()
            return True

    for folder, name, content in (("one", "a.dat", b"first"), ("two", "b.dat", b"second")):
        path = root / "jobs" / folder
        path.mkdir(parents=True)
        (path / name).write_bytes(content)
    servers = []
    (root / ".sync-test").touch()
    for name in ("Slow", "Fast", "Cancel"):
        (root / name).mkdir()
        server = await asyncssh.create_server(Login, "127.0.0.1", 0,
            server_host_keys=[asyncssh.generate_private_key("ssh-ed25519")],
            sftp_factory=lambda chan: asyncssh.SFTPServer(chan, chroot=os.fsencode(root)))
        servers.append(server)
    try:
        env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root), FREESCP_KEYCHAIN="off",
                   WINSCP_UITEST="tab-test|ssh", WINSCP_QUERY_ANSWER="Connect Once",
                   WINSCP_PROMPT_ANSWERS="test-Fast", SSH_AUTH_SOCK="",
                   TEST_PORTS=",".join(str(s.get_port()) for s in servers))
        app = await asyncio.create_subprocess_exec(sys.argv[1], env=env, stderr=asyncio.subprocess.PIPE)
        try:
            _, output = await asyncio.wait_for(app.communicate(), 35)
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
        print(output.decode())
        assert app.returncode == 0 and fast.is_set()
        for text in (b"[query] Fast", b"[query] Slow", b"[prompt] Fast"):
            assert text in output, text
        print("PASS individually attributed SFTP identity and password prompts")
    finally:
        for server in servers:
            server.close()
            await server.wait_closed()


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
