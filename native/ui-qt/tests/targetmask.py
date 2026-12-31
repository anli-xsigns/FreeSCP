"""Exercise F5 and F6, queued retries and explicit target names."""
import asyncio
from pathlib import Path
import sys
import tempfile
from sync_servers import backend


async def run(root):
    (root/".sync-test").touch()
    tree=root/"right"
    tree.mkdir()
    (tree/"down.txt").write_text("remote")
    (root/"input").mkdir()
    (root/"out").mkdir()
    (root/"input/tree/nested").mkdir(parents=True)
    (root/"input/tree/nested/leaf").write_text("data")
    for name in ("Bericht.txt","move.txt","keep.txt","plain.txt","A.txt","B.txt"):
        (root/"input"/name).write_text(name)
    async with backend("sftp",root) as server:
        env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),
                 FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),
                 WINSCP_QUERY_ANSWER="Connect Once",WINSCP_UITEST="target-mask-test",
                 SYNC_PASSWORD=server.password,SYNC_PORT=str(server.port))
        app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
        try:
            assert await asyncio.wait_for(app.wait(),45)==0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
    assert (root/"out/Archiv.txt").read_text()=="Bericht.txt"
    assert (root/"out/moved.txt").read_text()=="move.txt"
    assert (root/"out/plain.txt").read_text()=="plain.txt"
    assert not (root/"out/cancel.txt").exists()
    assert (root/"out/nested-copy/nested/leaf").read_text()=="data"
    for stem in ("A","B"):
        assert (tree/(stem+".bak")).read_text()==stem+".txt"
    assert (root/"input/local.txt").read_text()=="remote" and not (tree/"down.txt").exists()
    print("PASS names, bytes and source retention")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp)))
