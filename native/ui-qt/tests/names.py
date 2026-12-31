"""Compare reviewed destination names to a local and remote test tree."""
import asyncio
from pathlib import Path
import sys
import tempfile
from sync_servers import backend


async def run(root):
    (root/".sync-test").touch()
    tree=root/"right"
    (tree/"dest").mkdir(parents=True)
    (root/"out").mkdir()
    (root/"download").mkdir()
    for src in (root/"tree?",tree/"remote?"):
        (src/"nested:").mkdir(parents=True)
        for name in ("CON.txt","skip?","nested:/Grüße.txt","a:b","a?b","a_b","trail."):
            (src/name).write_text(name)
    for folder in ("encoded","round-remote","round-local","Grün?/sub?"):
        (root/folder).mkdir(parents=True)
    for name in ("Frage?.txt","Frage%3F.txt"):
        (root/"Grün?/sub?"/name).write_text(name)
    async with backend("sftp",root) as server:
        env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),
                 FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),
                 WINSCP_QUERY_ANSWER="Connect Once",WINSCP_UITEST="names-test",
                 SYNC_PASSWORD=server.password,SYNC_PORT=str(server.port))
        app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
        try:
            assert await asyncio.wait_for(app.wait(),45)==0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
    for folder in (root/"out/tree_",tree/"dest/tree_",root/"download/remote_"):
        assert (folder/"nested_/Grüße.txt").is_file()
        assert (folder/"a_b").read_text()=="a_b"
        assert (folder/"trail_").is_file() and not (folder/"skip_").exists()
        assert {(folder/p).read_text() for p in ("a_b (2)","a_b (3)")}=={"a:b","a?b"}
    assert (root/"out/tree_/_CON.txt").read_bytes()==b"keep"
    print("PASS reserved names, collisions, Unicode, preset, cancel, skip, nested local and SFTP")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
