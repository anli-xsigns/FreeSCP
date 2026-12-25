"""Local only. Run with the UI build directory, asyncssh and OpenSSH tools."""
import asyncio
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

import asyncssh


async def test(root, env):
    ui = Path(sys.argv[1]).resolve()
    a, b = root / "first", root / "second"
    for path in (a, b):
        subprocess.run(["ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-C", "duplicate",
                        "-f", path], env=env, check=True)
    target = asyncssh.read_public_key(str(b) + ".pub")
    blob = target.export_public_key().decode().split()[1]
    env.update(TEST_PUBLIC=blob, TEST_FP=target.get_fingerprint())
    offers = []

    class Server(asyncssh.SSHServer):
        def public_key_auth_supported(self):
            return True

        def validate_public_key(self, username, key):
            offers.append(key.public_data)
            return key.public_data == target.public_data

    async def run(*command, success=True, **extra):
        proc = await asyncio.create_subprocess_exec(*command, env=dict(env, **extra),
            stdout=asyncio.subprocess.PIPE, stderr=asyncio.subprocess.STDOUT)
        try:
            out = (await asyncio.wait_for(proc.communicate(), 30))[0].decode(errors="replace")
        finally:
            if proc.returncode is None:
                proc.kill()
                await proc.wait()
        assert (proc.returncode == 0) == success, out[-900:]
        if len(command)==1:
            assert "PASS agent" in out, out[-500:]
            print(extra["WINSCP_UITEST"], "PASS", flush=True)
        return out

    def add(*args):
        subprocess.run(["ssh-add", *args], check=True, env=env, timeout=8)

    async with await asyncssh.listen("127.0.0.1", 0, server_factory=Server,
            server_host_keys=[asyncssh.generate_private_key("ssh-ed25519")],
            sftp_factory=lambda ch: asyncssh.SFTPServer(ch, chroot=str(root / "remote"))) as server:
        cli = [ui / "freescp-bridge-cli", "user=test", f"port={server.get_port()}"]
        add(a, b)
        for phase in ("select", "reorder", "missing", "offline"):
            if phase=="reorder":
                add("-d", a)
                add(a)
            if phase=="missing":
                add("-d", b)
            if phase=="offline":
                env["SSH_AUTH_SOCK"]=str(root / "absent")
            await run(ui / "test_sync_ui", WINSCP_UITEST="agent-test|" + phase)
            offers.clear()
            present = phase in ("select", "reorder")
            out = await run(*cli, "identity=" + blob, "--", success=present)
            if present:
                assert offers and set(offers)=={target.public_data}
            else:
                assert not offers and "unavailable" in out, out[-500:]
            print("PASS server", phase, len(offers), flush=True)
        await run(*cli, "agent=0", "key=" + str(b), "--")
        assert offers and set(offers)=={target.public_data}
        print("PASS file key")


with tempfile.TemporaryDirectory(dir="/tmp") as tmp:
    root=Path(tmp).resolve()
    (root / "remote").mkdir()
    (root / ".sync-test").touch()
    sock=root / "agent"
    env=dict(os.environ, HOME=str(root), CFFIXED_USER_HOME=str(root), SYNC_ROOT=str(root),
             SSH_AUTH_SOCK=str(sock), FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen",
             FREESCP_LANGUAGE="en_US", APPLE_SSH_ADD_BEHAVIOR="openssh")
    with subprocess.Popen(["ssh-agent", "-D", "-a", sock], env=env, stdout=subprocess.DEVNULL) as agent:
        try:
            for _ in range(100):
                if sock.exists():
                    break
                time.sleep(.02)
            assert sock.exists() and agent.poll() is None
            asyncio.run(test(root,env))
        finally:
            agent.terminate()
