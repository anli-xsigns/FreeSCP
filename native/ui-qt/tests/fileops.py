"""Run file operations against disposable fixtures only."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
from sync_servers import backend


async def run(root, protocol):
    (root / ".sync-test").touch()
    tree = root / "right"
    for folder in (tree, root / "local"):
        folder.mkdir()
        for name in ("item", "item2", "item3", "exists"):
            (folder / (name+".txt")).write_text(name)
        for name in ("link", "changed", "denied"):
            (folder/name).symlink_to("./item3.txt")
        (folder/"broken").symlink_to("missing")
        os.link(folder/"item2.txt", folder/"hard")
        (folder/"batch/sub").mkdir(parents=True)
        (folder/"batch/alias").symlink_to("../folder")
        for name,mode in (("a",0o600),("sub/b",0o640),("skip",0o600),("locked",0o600)):
            file=folder/"batch"/name
            file.write_text(name)
            file.chmod(mode)
            os.utime(file,(1700000000,1700000000))
        (folder/"batch/sub").chmod(0o700)
        (folder/"folder").mkdir()
        (folder/"folder/child").write_text("unchanged")
        for n, name in enumerate(("item3.txt","folder","folder/child","exists.txt")):
            os.utime(folder/name,(1700000000+n,1700000000+n))
    from asyncssh.sftp import SFTPServerHandler, FXP_EXTENDED_REPLY
    from asyncssh.packet import UInt32, String
    extension = b"owner-group-query@generic-extensions"
    lookups=[]
    limited=False
    async def lookup(handler, packet):
        kind = packet.get_byte()
        lookups.append(kind)
        values = ["Alpha [12345]", "alpha [12346]"] if kind==1 else ["Crew [3344]"]
        if limited:
            values=["Alpha [44321]"] if kind==1 else []
        class Response:
            def encode(self, version):
                return String(b"owner-group-query-reply@generic-extensions")+UInt32(len(values))+b"".join(String(n) for n in values)
        return Response()
    SFTPServerHandler._extensions = SFTPServerHandler._extensions + [(extension,b"1")]
    SFTPServerHandler._return_types = {**SFTPServerHandler._return_types, extension: FXP_EXTENDED_REPLY}
    SFTPServerHandler._packet_handlers = {**SFTPServerHandler._packet_handlers, extension: lookup}
    async with backend(protocol, root) as server:
        server.ownership={b"a":(12345,3344),b"b":(12346,3344)}
        server.time_fixture=True
        server.link_fixture=True
        env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                   WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="fileops-test|"+protocol,
                   SYNC_PASSWORD=server.password, SYNC_PORT=str(server.port))
        app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
        try:
            assert await asyncio.wait_for(app.wait(), 90) == 0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
        print("virtual ownership",server.ownership)
        assert server.ownership=={b"item3.txt":(12346,3344),b"a":(12345,3344),b"b":(12346,3344)},server.ownership
    limited=True
    for case in ["limited","missing"]:
        if case=="missing":
            SFTPServerHandler._extensions=[row for row in SFTPServerHandler._extensions if row[0]!=extension]
        async with backend(protocol,root) as server:
            env.update(SYNC_PASSWORD=server.password,SYNC_PORT=str(server.port),WINSCP_UITEST="fileops-test|"+case)
            app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
            try:
                assert await asyncio.wait_for(app.wait(),30)==0
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
    print("PASS limited and unavailable account lists, retained known values, independent server IDs")
    for folder in (tree, root / "local"):
        for name,mode in (("a",0o611),("sub/b",0o641),("skip",0o600),("locked",0o600),("sub",0o710)):
            file=folder/"batch"/name
            assert file.stat().st_mode&0o777==mode,(file,oct(file.stat().st_mode))
            if file.is_file():
                assert int(file.stat().st_mtime)==1700000000
        assert (folder/"P-file-07.txt").read_text()=="item"
        assert (folder/"P-file2-08.txt").read_text()=="existing target"
        for name in ("item2","item3","exists"):
            assert (folder/(name+".txt")).read_text()==name
        assert int((folder/"item3.txt").stat().st_mtime)==1704103200
        assert int((folder/"folder").stat().st_mtime)==1704103200
        assert int((folder/"folder/child").stat().st_mtime)==1700000002
        assert int((folder/"exists.txt").stat().st_mtime)==(1700000003 if folder==tree else 1704103200)
        assert os.readlink(folder/"link")=="./exists.txt"
        assert (folder/"broken").resolve()==(folder/"exists.txt").resolve()
        assert os.readlink(folder/"changed")=="item2.txt"
        assert os.readlink(folder/"denied")=="./item3.txt"
        assert not list(folder.glob(".freescp-link-*"))
    assert 1 in lookups and 2 in lookups
    print("PASS nested local/SFTP preview, distinct bit masks, deselection, protected entries, links, changed state and isolated retry")
    print("PASS user/group query, case-sensitive names and numeric filters")
    print("PASS local and SFTP links, relative and absolute targets, broken, changed, denied, hard links")
    print("PASS local and SFTP timestamps, mixed selection, nonrecursive, coarse time, denial and opt-in")
    print("PASS local and SFTP preview, extensions, numbering, collisions and partial failure")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve(),"sftp"))
