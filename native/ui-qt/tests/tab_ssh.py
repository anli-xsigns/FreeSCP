"""Exercise the same Qt tab fixture with temporary SFTP identities (requirements-sync.txt)."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
import asyncssh


async def run(root):
    fast = asyncio.Event()

    drops = {}
    offsets = {}
    spans = {}

    class Outage(asyncssh.SFTPServer):
        def __init__(self, chan):
            super().__init__(chan, chroot=os.fsencode(root))
            self.conn = chan.get_connection()
            self.dropped = False
            self.seen = set()

        def interrupt(self, handle, offset, direction):
            name = Path(os.fsdecode(handle.name)).name.removesuffix(".filepart")
            if name == "nav.bin" and offset:
                user = self.conn.get_extra_info("username")
                port = self.conn.get_extra_info("sockname")[1]
                now = asyncio.get_running_loop().time()
                spans.setdefault((user, direction, port), [now, now])[1] = now
            if name == "retry-peer.bin" and direction != "up":
                return
            if name.startswith("retry-") and name not in self.seen:
                self.seen.add(name)
                offsets.setdefault(name, []).append(offset)
                print("retry offset", name, offset, flush=True)
            if name == "denied.bin":
                raise asyncssh.SFTPPermissionDenied("Permission denied")
            if not name.startswith("retry-") or offset < (786432 if name == "retry-down.bin" else 131072):
                return
            if not self.dropped and (name not in drops or name == "retry-forever.bin"):
                self.dropped = True
                drops[name] = drops.get(name, 0) + 1
                print("outage", name, offset, drops[name], flush=True)
                self.conn.abort()
            if self.dropped:
                raise asyncssh.SFTPFailure("disconnected")

        def read(self, handle, offset, size):
            self.interrupt(handle, offset, "down")
            return super().read(handle, offset, size)

        def write(self, handle, offset, data):
            self.interrupt(handle, offset, "up")
            return super().write(handle, offset, data)

    class Login(asyncssh.SSHServer):
        # A real password prompt can be reused on a worker. Challenge answers cannot.
        def kbdint_auth_supported(self):
            return False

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
            sftp_factory=Outage)
        servers.append(server)
    try:
        env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root), FREESCP_KEYCHAIN="off",
                   WINSCP_UITEST="tab-test|ssh", WINSCP_QUERY_ANSWER="Connect Once",
                   WINSCP_PROMPT_ANSWERS="test-Fast", SSH_AUTH_SOCK="",
                   TEST_PORTS=",".join(str(s.get_port()) for s in servers))
        if "--network" in sys.argv: env["TEST_NETWORK"]="1"
        app = await asyncio.create_subprocess_exec(sys.argv[1], env=env, stderr=asyncio.subprocess.PIPE)
        try:
            _, output = await asyncio.wait_for(app.communicate(), 300 if "--network" in sys.argv else 155)
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
        print(output.decode())
        assert app.returncode == 0 and fast.is_set()
        a = spans[("Slow", "up", servers[0].get_port())]
        b = spans[("Fast", "down", servers[1].get_port())]
        print("Server payload times", spans)
        assert max(a[0], b[0]) < min(a[1], b[1]), (a, b)
        print("PASS overlapping payloads across servers")
        assert drops == {"retry-up.bin": 1, "retry-down.bin": 1, "retry-move.bin": 1, "retry-forever.bin": 4,
                         "retry-peer.bin": 1, "retry-changed.bin": 1, "retry-cancel.bin": 1, "retry-remove.bin": 1}, drops
        for name in ("retry-up.bin", "retry-down.bin"):
            # Initial transfer, read-only prefix verification from byte zero,
            # then a new worker connection continuing at the checked offset.
            assert len(offsets[name]) == 3 and offsets[name][:2] == [0, 0], offsets
            assert 0 < offsets[name][2] < 1048576, offsets
        for text in (b"[query] Fast", b"[query] Slow", b"[prompt] Fast"):
            assert text in output, text
        print("PASS individually attributed SFTP identity and password prompts")
    finally:
        for server in servers:
            server.close()
            await server.wait_closed()


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
