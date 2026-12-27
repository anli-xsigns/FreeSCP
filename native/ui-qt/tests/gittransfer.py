import asyncio,os,sys,subprocess,tempfile
from pathlib import Path
from sync_servers import backend
async def run(root):
    (root/".sync-test").touch()
    remote=root/"right"
    remote.mkdir()
    repo=root/"repo"
    repo.mkdir()
    env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),SYNC_ROOT=str(root),
             GIT_CONFIG_NOSYSTEM="1",GIT_CONFIG_GLOBAL="/dev/null",GIT_ALLOW_PROTOCOL="",FREESCP_KEYCHAIN="off",
             QT_QPA_PLATFORM="offscreen",WINSCP_UITEST="git-upload-test",DASH_SHOT=os.getenv("DASH_SHOT",""),
             WINSCP_QUERY_ANSWER="Connect Once")
    def git(*args):
        return subprocess.check_output(["git","-c","user.name=Fixture","-c","user.email=test@example.invalid",*args],
                                       cwd=repo,env=env,timeout=15)
    git("init","-b","main")
    for name in ("old","gone","edited"):
        (repo/name).write_bytes(name.encode())
    for name in ("old","gone"):
        (remote/name).write_bytes(b"retain")
    git("add",".")
    git("commit","-m","base")
    (repo/"old").rename(repo/"new name")
    (repo/"gone").unlink()
    (repo/"edited").write_bytes(b"commit\r\n\x00")
    (repo/"sub").mkdir()
    (repo/"sub/inside").write_bytes(b"nested")
    (repo/"skip.secret").write_bytes(b"skip")
    (repo/"escape").symlink_to("../right/gone")
    git("add","-A")
    git("commit","-m","target")
    (repo/"edited").write_bytes(b"dirty")
    (repo/"explicit").write_bytes(b"chosen")
    (repo/"untracked").write_bytes(b"no")
    async with backend("sftp",root) as server:
        env.update(SYNC_PORT=str(server.port),SYNC_PASSWORD=server.password)
        app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
        try:
            assert await asyncio.wait_for(app.wait(),100)==0
        finally:
            if app.returncode==None:
                app.kill()
                await app.wait()
        actual={str(p.relative_to(remote)):p.read_bytes() for p in remote.rglob("*") if p.is_file()}
        print("files",sorted(actual))
        assert actual=={"old":b"retain","gone":b"retain","new name":b"old","edited":b"commit\r\n\x00",
                        "sub/inside":b"nested","explicit":b"chosen!"}
        print("PASS SFTP exact bytes, hierarchy, opt-in, exclusions, link and former paths")
with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
