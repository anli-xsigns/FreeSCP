"""Disposable Git repositories. No remotes, global configuration or credential helpers."""
import os,subprocess as sp,sys,tempfile,time
from pathlib import Path
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp).resolve()
    (root/".sync-test").touch()
    env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),SYNC_ROOT=str(root),
             GIT_CONFIG_NOSYSTEM="1",GIT_CONFIG_GLOBAL="/dev/null",GIT_ALLOW_PROTOCOL="",FREESCP_KEYCHAIN="off",
             QT_QPA_PLATFORM="offscreen",WINSCP_UITEST="git-test",DASH_SHOT=os.getenv("DASH_SHOT",""))
    def git(*args,code=0):
        result=sp.run(["git","-c","user.name=Fixture","-c","user.email=test@example.invalid",*args],
                      cwd=repo,env=env,capture_output=True,timeout=30)
        assert result.returncode==code,(args,result.stderr[:160])
        return result.stdout
    for label in ("first","second","large"):
        repo=root/label
        repo.mkdir()
        git("init","-b","main")
        (repo/"both").write_text("old")
        if label=="first":
            for name in ("old name","clean","conflict","changed"):
                (repo/name).write_text(name)
            (repo/".gitignore").write_text("ignored\n")
        elif label=="second":
            (repo/"inner").mkdir()
            (repo/"inner/tracked").write_text("base")
        else:
            (repo/"first").touch()
            for i in range(10000): (repo/str(i)).touch()
            continue
        git("add",".")
        git("commit","-m","base")
        if label=="first":
            git("switch","-c","side")
            (repo/"conflict").write_text("side")
            git("commit","-am","side")
            git("switch","main")
            (repo/"conflict").write_text("main")
            git("commit","-am","main")
            git("merge","side",code=1)
            git("mv","old name","new ü name")
            (repo/"added").touch()
            (repo/"both").write_text("staged")
            git("add","both","added")
            (repo/"both").write_text("local")
            (repo/"changed").write_text("local")
            (repo/"ignored").touch()
            (repo/"untracked").touch()
            ref=git("status","--porcelain=v1","-z")
            assert b"MM both\0" in ref and b"UU conflict\0" in ref and "R  new ü name".encode() in ref
        else:
            (repo/"inner/tracked").write_text("other")
    def snapshot():
        files=[p for p in (root/"first").iterdir() if p.is_file()]
        files.extend(root.glob("*/.git/index"))
        return {p:(p.read_bytes(),p.stat().st_mtime_ns) for p in files}
    original=snapshot()
    with sp.Popen([sys.argv[1]],env=env) as proc:
        try:
            for _ in range(1200):
                if proc.poll()!=None: break
                if (root/"change").exists():
                    (root/"second/both").write_text("new bytes")
                    (root/"done").touch()
                    break
                time.sleep(.05)
            assert proc.wait(timeout=40)==0
        finally:
            if proc.poll()==None: proc.kill()
    assert snapshot()==original
    print("PASS unchanged work files and index contents and timestamps")
