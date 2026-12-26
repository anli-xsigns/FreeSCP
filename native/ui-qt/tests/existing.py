"""Check actual SFTP OPEN flags, startup, replacement saves and shutdown."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
import asyncssh


async def run(root):
    (root/".sync-test").touch()
    local,remote=root/"local",root/"right"
    for tree in (local,remote):
        (tree/"sub").mkdir(parents=True)
        (tree/"skip").mkdir()
        for name in ("equal","first","sub/update","ignored.log","skip/file","gone","race","deleted","blocked","empty"):
            (tree/name).write_bytes(b"before")
    (remote/"link").symlink_to("equal")
    for name in ("first","ignored.log","skip/file","gone","race","blocked","link","new"):
        (local/name).write_bytes(b"new")
    (local/"empty").write_bytes(b"")
    (local/"missing").mkdir()
    (local/"missing/file").write_bytes(b"data")
    (remote/"gone").unlink()
    opened=[]
    writes=[]

    class Server(asyncssh.SSHServer):
        def begin_auth(self,user):
            return False

    class Data(asyncssh.SFTPServer):
        def open(self,path,pflags,attrs):
            if pflags & asyncssh.FXF_WRITE:
                opened.append((path,pflags))
                if path==b"/race" and (remote/"race").exists():
                    (remote/"race").unlink()
                if path==b"/disconnect":
                    self.channel.get_connection().abort()
                    raise asyncssh.SFTPFailure("connection dropped")
                if path==b"/blocked":
                    raise asyncssh.SFTPPermissionDenied("test refusal")
            return super().open(path,pflags,attrs)

        def write(self,file_obj,offset,data):
            writes.append((Path(os.fsdecode(file_obj.name)).name,len(data)))
            return super().write(file_obj,offset,data)

    async with await asyncssh.listen("127.0.0.1",0,server_factory=Server,
            server_host_keys=[asyncssh.generate_private_key("ssh-ed25519")],
            sftp_factory=lambda ch: Data(ch,chroot=str(remote))) as listener:
        for phase in ("create","restart","disconnect","background"):
            if phase=="disconnect":
                (remote/"disconnect").write_bytes(b"before")
                (local/"disconnect").write_bytes(b"changed")
            env=dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                     FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                     WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="existing-test|"+phase,
                     WINSCP_KEEP_MS="8300" if phase=="create" else "1600",SYNC_PORT=str(listener.get_port()))
            if phase=="background": env.pop("WINSCP_KEEP_MS")
            proc=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
            try:
                if phase=="create":
                    for _ in range(100):
                        if (remote/"first").read_bytes()==b"new" or proc.returncode is not None:
                            break
                        await asyncio.sleep(.03)
                    assert (remote/"first").read_bytes()==b"new"
                    (local/"replacement").write_bytes(b"after!")
                    os.replace(local/"replacement",local/"sub/update")
                    (local/"deleted").unlink()
                    (local/"brand-new").write_bytes(b"new")
                    await asyncio.sleep(5.6)
                    (local/"first").write_bytes(b"after stop")
                assert await asyncio.wait_for(proc.wait(),12)==0
            finally:
                if proc.returncode is None:
                    proc.kill()
                    await proc.wait()
    assert (remote/"disconnect").read_bytes()==b"before"
    assert any(path==b"/disconnect" for path,_ in opened)
    print("OPEN",opened,"WRITE",writes)
    assert all(not flags & (asyncssh.FXF_CREAT|asyncssh.FXF_TRUNC) for _,flags in opened)
    assert all(name not in (b"/ignored.log", b"/skip/file", b"/link") for name,_ in opened)
    assert (remote/"sub/update").read_bytes()==b"after!"
    assert (remote/"first").read_bytes()==b"new" and not (remote/"empty").read_bytes()
    for name in ("new","brand-new","race","gone","missing"):
        assert not (remote/name).exists(), name
    for name in ("ignored.log","skip/file","blocked","deleted"):
        assert (remote/name).read_bytes()==b"before", name
    assert (remote/"equal").read_bytes()==b"watch" and not (remote/"not-there").exists()
    assert sorted(writes)==[("equal",5),("first",3),("update",6)]
    print("PASS start, stop, atomic save, missing target, open race, denied write, exclusion, link, restart and disconnect")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
