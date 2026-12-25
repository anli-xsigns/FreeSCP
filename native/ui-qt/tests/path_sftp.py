"""Offscreen breadcrumb tests with an isolated loopback SFTP server."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
import asyncssh


class Login(asyncssh.SSHServer):
    def begin_auth(self, username):
        return False


async def run(root):
    server = root / "server"
    for directory in (root, server):
        (directory / "Ü Test/Ü Test/Bilder" / ("Überblick 名字 " * 5 + "Fin")).mkdir(parents=True)
        (directory / "file").touch()
    (server / "root").mkdir()
    async with await asyncssh.create_server(
        Login, "127.0.0.1", 0, server_host_keys=[asyncssh.generate_private_key("ssh-ed25519")],
        sftp_factory=lambda channel: asyncssh.SFTPServer(channel, chroot=os.fsencode(server))
    ) as listener:
        for scale in ("1", "2"):
            env = dict(HOME=str(root), CFFIXED_USER_HOME=str(root), PATH="/usr/bin:/bin",
                       QT_QPA_PLATFORM="offscreen", QT_SCALE_FACTOR=scale, FREESCP_KEYCHAIN="off")
            proc = await asyncio.create_subprocess_exec(sys.argv[1], str(root),
                str(listener.get_port()), "sftp", env=env)
            try:
                if await asyncio.wait_for(proc.wait(), 90):
                    raise RuntimeError("Path test failed at scale " + scale)
            finally:
                if proc.returncode is None:
                    proc.kill()
                    await proc.wait()


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
