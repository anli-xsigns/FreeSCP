"""Check archives inside disposable fixtures."""
import asyncio,tarfile
import os
from pathlib import Path
import sys
import tempfile
from sync_servers import backend,docker

async def run(root,protocol):
    (root/".sync-test").touch()
    (root/"right").mkdir()
    async with backend(protocol,root) as server:
        if protocol=="scp":
            right=root/'right'
            (right/'folder'/'empty').mkdir(parents=True)
            (right/'folder'/'data').write_bytes(b'content')
            (right/'folder'/'link').symlink_to('/tmp')
            (right/"- $ ' name").write_bytes(b'special')
            (right/'locked').write_bytes(b'locked')
            with tarfile.open(right/'clean.tar.gz','w:gz') as out:
                for n in ['folder/data','folder/empty',"- $ ' name"]:
                    out.add(right/n,arcname=n)
            (right/'extracted').mkdir()
            (right/'extracted'/"- $ ' name").write_bytes(b'old')
            (right/'blocked').symlink_to('folder')
            with tarfile.open(right/'large.tar.gz','w:gz',dereference=True) as t:
                for path in ['first/data','second/data']+[f'first/{i}' for i in range(2000)]:
                    t.add(right/'folder'/'data',arcname=path)
            (right/'broken.tar.gz').write_bytes(b'invalid')
            server.before()
            docker('exec',server.container,'apk','add','--no-cache','python3')
            docker('exec',server.container,'chmod','000','/home/test/locked')
        env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),FREESCP_KEYCHAIN="off",
          QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),WINSCP_QUERY_ANSWER="Connect Once",
          WINSCP_UITEST="archive-test|"+protocol,SYNC_PASSWORD=server.password,SYNC_PORT=str(server.port))
        app=await asyncio.create_subprocess_exec(sys.argv[1],env=env,stdout=-1,stderr=-2)
        async def change():
            while not (root/"change").exists() and app.returncode is None: await asyncio.sleep(.05)
            if (root/"change").exists():
                docker("exec",server.container,"cp","/home/test/clean.tar.gz","/home/test/large.tar.gz")
                (root/"changed").touch()
        watcher=asyncio.create_task(change())
        try:
            reader=asyncio.create_task(app.communicate())
            try: output,_=await asyncio.wait_for(asyncio.shield(reader),45)
            except asyncio.TimeoutError:
                app.kill()
                output,_=await reader
                print(output.decode()[-550:])
                raise
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
        await watcher
        assert server.password.encode() not in output
        print(output.decode()[-1100:])
        if protocol=="scp" and app.returncode==0:
            calls=[line for line in output.decode().splitlines() if "archive request" in line]
            assert sum('"browse"' in s for s in calls)==3 and sum('"check"' in s for s in calls)==1
            print("PASS server requests",calls[-4:])
        assert app.returncode==0
        if protocol=='scp':
            docker('exec',server.container,'chmod','600','/home/test/locked')
            server.after()
            assert not list(right.glob('.freescp-*')) and not (right/'other.tar.gz').exists()
            with tarfile.open(right/'archive.tar.gz') as t:
                assert t.getnames()==['folder','folder/data','folder/empty','folder/link',"- $ ' name"]
                assert t.extractfile('folder/data').read()==b'content'
                assert t.extractfile("- $ ' name").read()==b'special'
                assert t.getmember('folder/link').issym()
            assert (right/'extracted'/'folder'/'data').read_bytes()==b'content'
            assert (right/'extracted'/'folder'/'empty').is_dir()
            assert (right/'extracted'/"- $ ' name").read_bytes()==b'old'
            assert not (right/'folder'/'folder').exists()
            print('PASS extracted contents and preserved conflict')
            print('PASS contents, nesting, symlink, empty directory, no partials')

def full_disk():
    import errno
    from unittest.mock import patch
    helper=Path(__file__).parents[1].joinpath("serverarchive.h").read_text().split('R"PY(')[1].split(')PY"')[0]
    scope={}
    exec(helper.split("try: result=")[0],scope)
    previous=os.getcwd()
    with tempfile.TemporaryDirectory() as tmp:
        try:
            Path(tmp,"data").write_bytes(b"input")
            Path(tmp,"old.tar.gz").write_bytes(b"original")
            with patch("os.fsync",side_effect=OSError(errno.ENOSPC,"full")):
                try:
                    scope["run"](dict(root=tmp,op="create",target="new.tar.gz",files=["data"]))
                except OSError as error:
                    assert error.errno==errno.ENOSPC
                else:
                    raise AssertionError("full disk")
            assert sorted(os.listdir(tmp))==["data","old.tar.gz"]
            assert Path(tmp,"data").read_bytes()==b"input" and Path(tmp,"old.tar.gz").read_bytes()==b"original"
            with tarfile.open("sample.tar.gz","w:gz") as t:
                t.add("data")
            args=dict(op="extract",archive="sample.tar.gz",target="out",root=tmp)
            args["key"]=scope["run"](dict(args,op="preview"))["key"]
            with patch("os.fsync",side_effect=OSError(errno.ENOSPC,"full")):
                assert scope["run"](args)["state"]=="partial" and not os.listdir("out")
            for names in [["/absolute"],["../parent"],["a","a"],[str(i) for i in range(4097)]]:
                with tarfile.open("sample.tar.gz","w:gz") as t:
                    for name in names: t.addfile(tarfile.TarInfo(name))
                try: scope["catalog"]("sample.tar.gz")
                except ValueError: pass
                else: raise AssertionError("unsafe archive accepted")
            import gzip
            bad=tarfile.TarInfo("wrong-size")
            bad.size=4096
            with gzip.open("sample.tar.gz","wb") as f: f.write(bad.tobuf()+bytes(1024))
            try: scope["catalog"]("sample.tar.gz")
            except (ValueError,tarfile.TarError): pass
            else: raise AssertionError("truncated member")
            print("PASS inconsistent size")
            scope["LIMIT"]=1
            with tarfile.open("sample.tar.gz","w:gz") as t: t.add("data")
            try: scope["catalog"]("sample.tar.gz")
            except ValueError: pass
            else: raise AssertionError("data limit")
            print("PASS path, count and size limits, partial extraction")
            print("PASS simulated full disk before publication")
        finally:
            os.chdir(previous)

full_disk()
for protocol in sys.argv[2:] or ["scp","sftp"]:
    with tempfile.TemporaryDirectory() as tmp:
        asyncio.run(run(Path(tmp).resolve(),protocol))
