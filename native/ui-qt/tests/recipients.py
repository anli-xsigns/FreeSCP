"""Synthetic credential routing checks. All connections and profiles are disposable."""
import asyncio
import socket
import contextlib
from pathlib import Path
import sys
import tempfile
import asyncssh


async def check(root):
    ui = Path(sys.argv[1]).resolve()
    (root / ".sync-test").touch()
    (root / "remote").mkdir()
    env = dict(HOME=str(root), CFFIXED_USER_HOME=str(root), FREESCP_KEYCHAIN="off",
               SSH_AUTH_SOCK=str(root / "none"), QT_QPA_PLATFORM="offscreen",
               WINSCP_INI=str(root / "engine.ini"), SYNC_ROOT=str(root), PATH="/usr/bin:/bin")

    async def run(*args, success=True, **settings):
        process = await asyncio.create_subprocess_exec(*args, env=dict(env, **settings),
                    stdout=asyncio.subprocess.PIPE, stderr=asyncio.subprocess.STDOUT)
        try:
            output = (await asyncio.wait_for(process.communicate(), 25))[0].decode(errors="replace")
        finally:
            if process.returncode is None:
                process.kill()
                await process.wait()
        assert (process.returncode == 0) == success, output[-400:]
        return output

    result = await run(ui / "test_sync_ui", WINSCP_UITEST="recipient-test")
    assert "PASS original recipient" in result
    print("PASS saved site, edited host, changed purpose, plain labels", flush=True)
    observed = []

    class Server(asyncssh.SSHServer):
        def __init__(self, role):
            self.role = role

        def password_auth_supported(self):
            return self.role != "challenge"

        def kbdint_auth_supported(self):
            return self.role == "challenge"

        def get_kbdint_challenge(self, username, lang, submethods):
            return "Challenge", "", "", [("One-time code:", False)]

        def validate_kbdint_response(self, username, responses):
            observed.append(("challenge", False))
            return False

        def validate_password(self, user, password):
            valid = password == self.role + "-fixture"
            observed.append((self.role, valid))
            return valid

        def connection_requested(self, host, port, origin, origin_port):
            return self.role == "jump" and host == "127.0.0.1" and port == target.get_port()

    async def listen(role):
        return await asyncssh.listen("127.0.0.1", 0, server_factory=lambda: Server(role),
            server_host_keys=[asyncssh.generate_private_key("ssh-ed25519")],
            sftp_factory=lambda channel: asyncssh.SFTPServer(channel, chroot=str(root / "remote")))

    async with await listen("target") as target, await listen("jump") as jump:
        cli = [ui / "freescp-bridge-cli", "agent=0", "user=fixture", f"port={target.get_port()}"]
        for tunnel in (False, True):
            observed.clear()
            opts = [f"tunnel=127.0.0.1:{jump.get_port()}:fixture:jump-fixture"] if tunnel else []
            out = await run(*cli, "pass=target-fixture", *opts, "--", "reconnect", "parallel")
            assert "RECONNECT ok=1" in out and "PARALLEL supported=1" in out, out[-300:]
            assert all(valid for _, valid in observed) and observed.count(("target", True)) >= 3, observed
            if tunnel:
                assert observed.count(("jump", True)) >= 3, observed
            print("PASS login, reconnect and parallel connection, tunnel", tunnel, flush=True)
        observed.clear()
        for _ in range(30):
            try:
                with contextlib.ExitStack() as stack:
                    for offset in range(3):
                        s=stack.enter_context(socket.socket())
                        s.bind(("127.0.0.1",base+offset if offset else 0))
                        if not offset:
                            base=s.getsockname()[1]
                break
            except (OSError,OverflowError):
                continue
        else:
            raise AssertionError("no free range")
        for i in range(3):
            paths=[root/f"item{i}-{j}" for j in range(2)]
            for j,path in enumerate(paths):
                path.write_bytes(bytes([65+i*2+j])*131072)
            await run(*cli,"pass=target-fixture",*opts,"--","pair|"+"|".join(map(str,paths)),
                      FREESCP_TUNNEL_PORTS=f"{base}-{base+2}")
            for path in paths:
                assert (root/"remote"/path.name).read_bytes()==path.read_bytes()
            for port in range(base,base+3):
                with socket.socket() as s:
                    s.settimeout(1)
                    assert s.connect_ex(("127.0.0.1",port))!=0
        print("PASS three concurrent tunnel ports, repeated shutdown, no listener",flush=True)
        observed.clear()
        key = root / "client"
        await run("ssh-keygen","-q","-t","ed25519","-N","key-fixture","-f",key)
        output = await run(*cli, f"key={key}", "pass=key-fixture", "--", success=False)
        assert "Authentication failed" in output, output[-200:]
        assert not observed, observed
        print("PASS key passphrase withheld at password prompt")
    async with await listen("challenge") as challenge:
        await run(ui / "freescp-bridge-cli", "agent=0", "user=fixture", f"port={challenge.get_port()}",
                  "pass=target-fixture", "--", success=False)
        assert not observed, observed
        print("PASS no automatic answer to unrelated challenge")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(check(Path(tmp).resolve()))
