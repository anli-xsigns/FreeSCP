"""Eight-hour offscreen soak. --probe exercises the harness only."""
import asyncio
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import platform
import secrets
import subprocess
import sys
import tempfile
import time

import asyncssh

APP = Path(sys.argv[1]).resolve()
PROBE = "--probe" in sys.argv
DURATION = 85 if PROBE else 8 * 3600
PERIOD = 30 if PROBE else 600


def log(*message):
    print(time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()), *message, flush=True)


def inventory(folder):
    return {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in folder.iterdir()}


async def exercise(root):
    resident = root / "resident"
    client = root / "client"
    remote = root / "remote"
    for folder in (remote, client, resident):
        folder.mkdir()
        if folder != remote:
            (folder / ".sync-test").touch()
    for name in ("source", "mirror"):
        (resident / name).mkdir()
    incoming = client / "downloads"
    incoming.mkdir()

    def env(home):
        return dict(PATH="/usr/bin:/bin", HOME=str(home), CFFIXED_USER_HOME=str(home),
                    XDG_CONFIG_HOME=str(home), QT_QPA_PLATFORM="offscreen",
                    SYNC_ROOT=str(home), FREESCP_KEYCHAIN="off", FREESCP_LANGUAGE="en_US")

    sessions = set()
    writes = Counter()
    key = asyncssh.generate_private_key("ssh-ed25519")
    password = secrets.token_hex(16)
    interrupt = False

    class Login(asyncssh.SSHServer):
        def connection_made(self, conn):
            self.conn = conn
            sessions.add(conn)

        def connection_lost(self, exc):
            sessions.discard(self.conn)

        def password_auth_supported(self):
            return True

        def validate_password(self, username, supplied):
            return username == "test" and supplied == password

    class Store(asyncssh.SFTPServer):
        def __init__(self, channel):
            super().__init__(channel, chroot=os.fsencode(remote))

        def open(self, path, flags, attrs):
            handle = super().open(path, flags, attrs)
            if flags & asyncssh.FXF_WRITE:
                writes[path] += 1
            return handle

        def read(self, handle, offset, size):
            if interrupt and offset >= 131072:
                self.connection.abort()
                raise asyncssh.SFTPFailure("intentional network interruption")
            return super().read(handle, offset, size)

    async def listen(port):
        return await asyncssh.listen("127.0.0.1", port, server_factory=Login,
                                     server_host_keys=[key], sftp_factory=Store)

    listener = await listen(0)
    port = listener.get_port()
    settings = client / "Soak/WinSCP.ini"
    settings.parent.mkdir()
    settings.write_text("[sites]\nSite\\host=127.0.0.1\nSite\\user=test\n"
                        f"Site\\port={port}\nSite\\pass={password}\n")
    cli_env = dict(env(client), WINSCP_SETTINGS_ORG="Soak")

    async def call(*args, code=0, seed=False):
        command = [APP.parent/"freescp-bridge-cli", "user=test", "host=127.0.0.1",
                   f"port={port}", "--", "ls"] if seed else [APP, *args, "--execute", "--json"]
        process = await asyncio.create_subprocess_exec(*command, cwd=client, env=cli_env,
                                                       stdout=-1, stderr=-1)
        try:
            out, _ = await asyncio.wait_for(process.communicate(), 40)
        finally:
            if process.returncode is None:
                process.kill()
                await process.wait()
        if not seed:
            result = json.loads(out)
            log(args[0], args[2], process.returncode, result.get("status"))
            assert process.returncode == result["code"] == code, (args[0], process.returncode)

    async def start(phase):
        proc = await asyncio.create_subprocess_exec(
            APP, cwd=resident, env=dict(env(resident), WINSCP_UITEST="soak-test|"+phase),
            stderr=stream, stdout=stream)
        log("app", phase, proc.pid)
        return proc

    async def stop(proc):
        marker = resident / "stop"
        marker.touch()
        try:
            assert await asyncio.wait_for(proc.wait(), 15) == 0, proc.returncode
        finally:
            marker.unlink(missing_ok=True)
            if proc.returncode is None:
                proc.kill()
                await proc.wait()
        log("app clean exit", proc.pid)

    expected = {}
    interrupted = 0
    slots = []
    snapshots = {}
    proc = None
    try:
        await call(seed=True)
        log("build", hashlib.sha256(APP.read_bytes()).hexdigest(), platform.system(),
            platform.machine(), platform.release(), "asyncssh", asyncssh.__version__)
        with (root/"app.log").open("wb", buffering=0) as stream:
            proc = await start("start")
            begin = time.monotonic()
            restart = False
            round_id = 0
            while True:
                elapsed = time.monotonic()-begin
                assert proc.returncode is None, proc.returncode
                if not restart and elapsed >= DURATION/2:
                    await stop(proc)
                    proc = await start("restart")
                    restart = True
                if elapsed >= round_id*PERIOD and elapsed < DURATION:
                    name = f"job-{round_id:03d}"
                    payload = hashlib.sha256(name.encode()).digest()*32768
                    expected[name] = hashlib.sha256(payload).hexdigest()
                    (client/name).write_bytes(payload)
                    await call("--upload", "Site", name, "/"+name)
                    assert inventory(remote) == expected
                    if round_id % 8 == 0:
                        interrupt = True
                        await call("--download", "Site", "/"+name, "downloads/"+name, code=9)
                        interrupt = False
                        interrupted += 1
                        assert not (incoming/name).exists()
                        log("interrupted download unpublished", name)
                    if round_id == 1:
                        listener.close()
                        await listener.wait_closed()
                        await asyncio.sleep(1)
                        assert not sessions
                        listener = await listen(port)
                        log("server restarted with same host identity")
                    await call("--download", "Site", "/"+name, "downloads/"+name)
                    assert inventory(incoming) == expected and sum(writes.values()) == len(expected)
                    await asyncio.sleep(0.3)
                    assert not sessions
                    round_id += 1
                    log("verified upload/download", round_id, "connections", len(sessions))
                text = (root/"app.log").read_text(errors="replace")
                slots = [int(line.split()[1]) for line in text.splitlines() if line.startswith("SLOT ")]
                assert all(b-a == 60 for a,b in zip(slots, slots[1:])), "missed or duplicated slot"
                assert len(slots) >= int(elapsed/60), "scheduler stalled"
                if slots and len(slots) > len(snapshots):
                    target = resident / "mirror"
                    for slot in slots:
                        path = target / str(slot)
                        assert path.read_text() == str(slot)
                        assert snapshots.setdefault(slot,path.stat().st_ino) == path.stat().st_ino
                    stats = subprocess.check_output(["ps","-o","rss=,time=","-p",str(proc.pid)],text=True)
                    log("scheduled", len(slots), "RSS_KiB CPU", stats.strip(), "elapsed", int(elapsed))
                if elapsed >= DURATION:
                    break
                await asyncio.sleep(min(5, DURATION-elapsed))
            await stop(proc)
            proc = None
        assert restart and interrupted and round_id >= 2 and slots
        assert inventory(remote) == inventory(incoming) == expected
        assert inventory(resident/"mirror") == inventory(resident/"source")
        assert len(slots) == len(inventory(resident/"source"))
        assert not sessions and not list(root.rglob("*.filepart"))
        assert not list(root.rglob("*.tmp")) and not list(root.rglob("*.lock"))
        log("PROBE ONLY" if PROBE else "PASS 8h", "seconds", int(time.monotonic()-begin),
            "jobs", round_id, "interruptions", interrupted, "scheduled", len(slots),
            "same bytes, no duplicate writes or orphan connections")
    finally:
        listener.close()
        for session in list(sessions):
            session.abort()
        await listener.wait_closed()
        if proc and proc.returncode is None:
            proc.kill()
            await proc.wait()
        if sys.exc_info()[0] and (root/"app.log").exists():
            for line in (root/"app.log").read_text(errors="replace").splitlines()[-10:]:
                if line.startswith(("sync test:", "SLOT ", "RESIDENT ")):
                    log(line)


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Assertions must be enabled")
    with tempfile.TemporaryDirectory() as tmp:
        asyncio.run(exercise(Path(tmp).resolve()))
    log("temporary profile removed")
