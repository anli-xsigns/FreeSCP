"""Disposable loopback servers for sync_e2e. Never use a saved user connection."""
from contextlib import asynccontextmanager
from pathlib import Path
import os
import secrets
import shutil
import subprocess
import sys


def unavailable(reason):
    print(reason, flush=True)
    sys.exit(1 if os.getenv("FREESCP_REQUIRE_SYNC_SERVERS") == "1" else 77)


def docker(*args, data=None):
    return subprocess.check_output(["docker", *args], input=data, timeout=90).decode().strip()


class Backend:
    port = 0
    password = ""

    def __init__(self, root):
        self.root = root
        self.operations = []

    @property
    def right(self):
        return self.root / "right"

    def before(self):
        self.operations.clear()

    def after(self):
        pass

    def remote_attributes(self):
        return None


class Scp(Backend):
    """Copy fixtures across the container boundary without mounting the host."""
    def __init__(self, root, container):
        super().__init__(root)
        self.container = container
        self.password = secrets.token_hex(16)
        self.port = int(docker("port", container, "22/tcp").split(":")[-1])
        self.step = 0

    def before(self):
        super().before()
        # Preserve remote changes across restarts unless the scenario edited the fixture.
        if self.step and self.previous == (self.root, metadata(self.right)):
            return
        self.step += 1
        docker("exec", self.container, "mv", "/home/test", f"/tmp/old-{self.step}")
        docker("cp", str(self.right), self.container + ":/home/test")
        docker("exec", self.container, "chown", "-R", "test:test", "/home/test")

    def after(self):
        shutil.rmtree(self.right)
        docker("cp", self.container + ":/home/test", str(self.right))
        self.previous = self.root, metadata(self.right)

    def remote_attributes(self):
        # ctime changes even when SCP preserves the original modification time.
        return sorted(docker("exec", self.container, "find", "/home/test", "-type", "f",
                             "-exec", "stat", "-c", "%n %i %y %z", "{}", ";").splitlines())


def metadata(root):
    return {p.relative_to(root): (p.stat().st_mtime_ns, p.stat().st_size, p.stat().st_ctime_ns)
            for p in root.rglob("*")}


@asynccontextmanager
async def scp_server(root, *, sftp=False):
    if not shutil.which("docker") or subprocess.call(
            ["docker", "info"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=20):
        unavailable("SCP requires a running Docker daemon")
    cid = docker("run", "--rm", "-d", "-p", "127.0.0.1::22", "alpine:3.23", "sleep", "300")
    try:
        server = Scp(root, cid)
        docker("exec", cid, "apk", "add", "--no-cache", "openssh-server", "openssh-client-common", "coreutils")
        docker("exec", cid, "adduser", "-D", "test")
        docker("exec", "-i", cid, "chpasswd", data=("test:" + server.password + "\n").encode())
        docker("exec", cid, "ssh-keygen", "-A")
        # The SCP-only tests must have no SFTP fallback.
        docker("exec", cid, "/usr/sbin/sshd", "-f", "/dev/null", "-o", "AllowUsers=test",
               "-o", "DisableForwarding=yes", "-o", "PasswordAuthentication=yes",
               *(["-o","Subsystem=sftp internal-sftp"] if sftp else []))
        yield server
    finally:
        docker("stop", "-t", "1", cid)


@asynccontextmanager
async def sftp_server(root):
    try:
        import asyncssh
    except ImportError as exc:
        unavailable(f"SFTP requires AsyncSSH in {sys.executable}: {exc}")

    server = Backend(root)
    server.password = secrets.token_hex(16)

    server.live_connections = 0
    server.opened_connections = 0

    class Auth(asyncssh.SSHServer):
        def connection_made(self, conn):
            server.live_connections += 1
            server.opened_connections += 1

        def connection_lost(self, exc):
            server.live_connections -= 1

        def password_auth_supported(self):
            return True

        def validate_password(self, username, password):
            return username == "test" and password == server.password

    server.first_offsets = []

    class Audit(asyncssh.SFTPServer):
        def rename(self, oldpath, newpath):
            if getattr(server,"template_fixture",False) and newpath.endswith(b"/refused.txt"):
                raise asyncssh.SFTPPermissionDenied("fixture refuses publish")
            if hasattr(server, "moves"):
                server.moves.append((oldpath,newpath))
                if oldpath.endswith(b"/Z.jpg"):
                    raise asyncssh.SFTPPermissionDenied("move fixture")
            if getattr(server, "trash_fixture", False):
                server.operations.append(("rename", oldpath))
                if oldpath.endswith(b"/denied"):
                    raise asyncssh.SFTPPermissionDenied("fixture rename denied")
            return super().rename(oldpath, newpath)

        def readlink(self, path):
            if getattr(server,"link_fixture",False):
                # Preserve relative link text in the chroot, including broken links.
                raw = os.readlink(self.map_path(path))
                return self.reverse_map_path(raw) if os.path.isabs(raw) else raw
            return super().readlink(path)

        def posix_rename(self, oldpath, newpath):
            if getattr(server,"link_fixture",False) and newpath.endswith(b"/denied"):
                raise asyncssh.SFTPPermissionDenied("test replacement refused")
            result=super().posix_rename(oldpath,newpath)
            if getattr(server,"drop_after_publish",False) and newpath==b"/drop":
                server.published+=1
                self.channel.get_connection().abort()
            return result

        def setstat(self, path, attrs):
            if hasattr(server,"folder_modes") and attrs.permissions is not None:
                server.folder_modes.append((os.path.basename(path),attrs.permissions & 0o777))
                if path.endswith(b"/mode-denied"):
                    raise asyncssh.SFTPPermissionDenied("test chmod refusal")
            if hasattr(server,"ownership") and (attrs.uid is not None or attrs.gid is not None):
                # Virtual identities only. Never change OS accounts or fixture ownership.
                if path.endswith(b"/exists.txt"):
                    raise asyncssh.SFTPPermissionDenied("intentional ownership refusal")
                server.ownership[os.path.basename(path)] = (attrs.uid, attrs.gid)
                return
            if getattr(server,"time_fixture",False) and attrs.mtime is not None:
                if path.endswith(b"/exists.txt"):
                    raise asyncssh.SFTPPermissionDenied("intentional timestamp refusal")
                if path.endswith(b"/folder"):
                    attrs.mtime -= attrs.mtime % 60
            return super().setstat(path,attrs)

        async def scandir(self, path):
            if hasattr(server,"filter_marker") and server.filter_marker.exists():
                server.operations.append(("filter-list",path))
            if getattr(server,"storage_fixture",False):
                server.operations.append(("list",path))
                if path.endswith(b"/denied"):
                    raise asyncssh.SFTPPermissionDenied("test")
                if path.endswith(b"/slow"):
                    import asyncio
                    await asyncio.sleep(0.4)
            async for entry in super().scandir(path):
                if hasattr(server,"ownership") and entry.filename in server.ownership:
                    entry.attrs.uid,entry.attrs.gid = server.ownership[entry.filename]
                yield entry

        async def statvfs(self, path):
            if hasattr(server, "space"):
                return await server.space(path)
            return super().statvfs(path)

        def record(self, handle, offset):
            if not hasattr(handle, "_first_offset"):
                handle._first_offset = offset
                server.first_offsets.append((os.path.basename(os.fsdecode(handle.name)), offset))

        def open(self, path, flags, attrs):
            if getattr(server,"edit_fixture",False) and (root/".read-fail").exists():
                raise asyncssh.SFTPPermissionDenied("cannot verify")
            if getattr(server,"edit_fixture",False) and (root/".write-fail").exists() and flags & asyncssh.FXF_WRITE:
                raise asyncssh.SFTPPermissionDenied("cannot upload")
            if getattr(server, "deny_fixture", False) and (root / ".deny").exists() and path.endswith(b"/blocked"):
                raise asyncssh.SFTPPermissionDenied("fixture read denied")
            if hasattr(server, "audit"):
                server.audit("open", path)
            server.operations.append(("open", path))
            return super().open(path, flags, attrs)

        def read(self, handle, offset, size):
            self.record(handle, offset)
            if getattr(server, "disconnect_fixture", False) and (
                    os.fsdecode(os.path.basename(handle.name)) == "offline" or
                    (os.fsdecode(os.path.basename(handle.name)) == "drop" and offset >= 131072)):
                self.connection.abort()
                raise asyncssh.SFTPFailure("disconnected")
            data = super().read(handle, offset, size)
            server.operations.append(("download", len(data)))
            return data

        def write(self, handle, offset, data):
            if getattr(server,"edit_fixture",False) and (root/".race").exists():
                (root/"right"/"note.txt").write_bytes(b"concurrent")
                (root/".race").unlink()
            if hasattr(server,"concurrent_write"):
                async def delayed():
                    await server.concurrent_write()
                    return asyncssh.SFTPServer.write(self,handle,offset,data)
                return delayed()
            self.record(handle, offset)
            server.operations.append(("upload", len(data)))
            return super().write(handle, offset, data)

        def remove(self, path):
            if getattr(server, "protect_retention", False) and path.startswith(b"/parent/bin/"):
                if Path(os.fsdecode(self.map_path(path))).read_bytes()==b"restricted":
                    raise asyncssh.SFTPPermissionDenied("retention fixture")
            if hasattr(server, "audit"):
                server.audit("remove", path)
            server.operations.append(("remove", path))
            return super().remove(path)

        def rmdir(self, path):
            if hasattr(server, "audit"):
                server.audit("rmdir", path)
            server.operations.append(("rmdir", path))
            return super().rmdir(path)

    async with await asyncssh.listen(
            "127.0.0.1", 0, server_factory=Auth,
            server_host_keys=[asyncssh.generate_private_key("ssh-ed25519")],
            sftp_factory=lambda channel: Audit(channel, chroot=str(server.right))) as listener:
        server.port = listener.get_port()
        yield server


@asynccontextmanager
async def backend(protocol, root):
    if protocol == "local":
        yield Backend(root)
    else:
        factory = {"scp": scp_server, "sftp": sftp_server}[protocol]
        async with factory(root) as server:
            yield server
