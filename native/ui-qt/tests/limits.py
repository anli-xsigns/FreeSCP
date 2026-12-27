"""Measure actual SFTP payload overlap across profiles and after a settings restart."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
import asyncssh


async def run(root):
    (root / ".sync-test").touch()
    samples = {}
    closing = "--close" in sys.argv
    rates = "--rates" in sys.argv

    class Login(asyncssh.SSHServer):
        def password_auth_supported(self):
            return True

        def validate_password(self, username, password):
            return password == "test-" + username

    class Meter(asyncssh.SFTPServer):
        def __init__(self, chan, home):
            super().__init__(chan, chroot=os.fsencode(home))
            self.user = chan.get_connection().get_extra_info("username")

        def write(self, handle, offset, data):
            name = Path(os.fsdecode(handle.name)).name
            assert self.user == (name[0] if rates else name if name.startswith("a") else "b")
            samples.setdefault(name, []).append(asyncio.get_running_loop().time())
            return super().write(handle, offset, data)

    servers = []
    for label in ("A", "B"):
        home = root / label
        home.mkdir()
        servers.append(await asyncssh.create_server(Login, "127.0.0.1", 0,
            server_host_keys=[asyncssh.generate_private_key("ssh-ed25519")],
            sftp_factory=lambda ch, home=home: Meter(ch, home)))
    try:
        files = ("a1", "a2", "b1") if rates else ("a1", "a2", "b1", "b2", "b3")
        for name in files:
            (root / name).write_bytes(os.urandom((24 if rates else 1) * 1024 * 1024))
        for phase in (("set", "rates") if rates else ("set", "close") if closing else ("set", "transfer", "reset")):
            env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                       QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root), FREESCP_KEYCHAIN="off",
                       WINSCP_UITEST="limits-test|" + phase, WINSCP_QUERY_ANSWER="Connect Once",
                       SSH_AUTH_SOCK="", TEST_PORTS=",".join(str(s.get_port()) for s in servers))
            if "--windows" in sys.argv:
                env["TEST_RATE_WINDOWS"]="1"
            app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
            try:
                assert await asyncio.wait_for(app.wait(), 95 if rates else 45) == 0
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
        if closing:
            assert (root / "a1").stat().st_size == 1024 * 1024
            assert not (root / "A/a1").exists() or (root / "A/a1").stat().st_size < 1024 * 1024
            files = files[1:]
        for name in files:
            assert (root / name).read_bytes() == (root / name[0].upper() / name).read_bytes()
            print(name, samples[name][0], samples[name][-1])
        if closing:
            print("PASS isolated cancellation, source retained and four background files identical")
            return
        if rates:
            print("PASS bandwidth and byte comparison")
            return
        assert samples["a1"][-1] < samples["a2"][0]
        first = ("a1", "b1", "b2")
        assert max(samples[n][0] for n in first) < min(samples[n][-1] for n in first)
        # Row 2 (b1) remains parked while b3 occupies its slot.
        assert not any(samples["b3"][0] < t < min(samples["b2"][-1], samples["a1"][-1])
                       for t in samples["b1"])
        print("PASS server and global limits, runtime changes and restart")
    finally:
        for server in servers:
            server.close()
            await server.wait_closed()


with tempfile.TemporaryDirectory() as temp:
    asyncio.run(run(Path(temp).resolve()))
