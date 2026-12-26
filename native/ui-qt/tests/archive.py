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
            server.before()
            docker('exec',server.container,'apk','add','--no-cache','python3')
            docker('exec',server.container,'chmod','000','/home/test/locked')
        env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),FREESCP_KEYCHAIN="off",
          QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),WINSCP_QUERY_ANSWER="Connect Once",
          WINSCP_UITEST="archive-test|"+protocol,SYNC_PASSWORD=server.password,SYNC_PORT=str(server.port))
        app=await asyncio.create_subprocess_exec(sys.argv[1],env=env,stdout=-1,stderr=-2)
        try:
            output,_=await asyncio.wait_for(app.communicate(),40)
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
        assert server.password.encode() not in output
        print(output.decode()[-750:])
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
            print("PASS simulated full disk before publication")
        finally:
            os.chdir(previous)

full_disk()
for protocol in sys.argv[2:] or ["scp","sftp"]:
    with tempfile.TemporaryDirectory() as tmp:
        asyncio.run(run(Path(tmp).resolve(),protocol))
