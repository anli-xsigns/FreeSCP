"""Clock jumps without changing host sleep or connectivity."""
import os,sys,tempfile,subprocess
from pathlib import Path
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp).resolve()
    (root/".sync-test").touch()
    (root/"note.txt").write_text("original")
    for folder in ("source","mirror"):
        (root/folder).mkdir()
    env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),SYNC_ROOT=str(root),
             FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",WINSCP_UITEST="soak-test|wake")
    subprocess.run([sys.argv[1]],env=env,timeout=25,check=True)
    assert (root/"note.txt").read_text()=="original"
    assert len(list((root/"mirror").iterdir()))==1
    print("PASS schedule and awake editor")
