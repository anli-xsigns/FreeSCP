"""Restart with clean and dirty source states and an interrupted record."""
import os,sys,tempfile,subprocess
from pathlib import Path

with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp).resolve()
    (root/".sync-test").touch()
    folder=root/"repo"
    folder.mkdir()
    (folder/"a").write_text("test")
    env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),SYNC_ROOT=str(root),
             GIT_CONFIG_NOSYSTEM="1",FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",
             DASH_SHOT=os.getenv("DASH_SHOT",""))
    for args in (["init","-q"],["add","a"],["-c","user.name=Fixture","-c","user.email=test@example.invalid","commit","-qm","first"]):
        subprocess.run(["git",*args],cwd=folder,env=env,check=True)
    for phase in ("seed","reload"):
        env["WINSCP_UITEST"]="deploy-history-test|"+phase
        result=subprocess.run([sys.argv[1]],env=env,timeout=30,stdout=-1,stderr=-2)
        assert b"SECRET-CONTENT" not in result.stdout
        print(result.stdout.decode()[-180:],flush=True)
        assert result.returncode==0 and b"PASS" in result.stdout
    assert (folder/"a").read_text()=="testSECRET-CONTENT"
    print("PASS filters, Git revision, local edits, interruption, retention and independent clear")
