"""Only disposable profiles. The normal test store must remain byte-identical."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as tmp:
    home=Path(tmp).resolve()
    (home/".sync-test").touch()
    env=dict(PATH=os.environ["PATH"],HOME=str(home),CFFIXED_USER_HOME=str(home),
             XDG_CONFIG_HOME=str(home),SYNC_ROOT=str(home),QT_QPA_PLATFORM="offscreen",
             FREESCP_KEYCHAIN="off",WINSCP_SETTINGS_ORG="Normal")
    default=home/"settings/Normal/WinSCP.ini"
    default.parent.mkdir(parents=True)
    default.write_text("[test]\nid=normal\n")
    before=default.read_bytes()
    def run(folder,phase,name,code=0):
        e=dict(env,WINSCP_UITEST=f"portable-test|{phase}|{name}")
        result=subprocess.run([sys.argv[1],"--portable",str(folder)],env=e,capture_output=True,timeout=15)
        assert result.returncode==code and (code or b"PASS portable" in result.stderr),result.stderr[-360:]
        assert default.read_bytes()==before
    for name in ("First","Second"):
        root=home/name
        (root/"keys").mkdir(parents=True)
        (root/"data").mkdir()
        key=root/"keys/test"
        key.write_text("synthetic-key-marker")
        run(root,"create",name)
        run(root,"restart",name)
        assert name.encode() in (root/"state/transfer-history.ini").read_bytes()
        for file in root.rglob("*"):
            if file.is_file() and file!=key:
                data=file.read_bytes()
                assert b"secret-marker" not in data and b"synthetic-key-marker" not in data
    moved=(home/"First").rename(home/"Disk ä")
    run(moved,"restart","First")
    (moved/"keys/test").unlink()
    run(moved,"missing","First")
    ini=moved/"Portable/WinSCP.ini"
    if os.getuid():
        for target in (ini,moved):
            mode=target.stat().st_mode
            target.chmod(0o400)
            try:
                run(moved,"restart","First",2)
            finally:
                target.chmod(mode)
    run(home/"absent","restart","First",2)
    run(home/"Second","restart","Second")
    normal=home/"Normal/WinSCP.ini"
    normal.parent.mkdir(exist_ok=True)
    sample=b"[sites]\nDefault\\host=example.invalid\n"
    normal.write_bytes(sample)
    for args,code in [(["--portable",str(moved),"--check-profile","First"],0),
                      (["--portable",str(moved),"--schedule-tick"],2),
                      (["--check-profile","First"],3),(["--check-profile","Default"],0)]:
        result=subprocess.run([sys.argv[1],*args],env=env,capture_output=True,timeout=10)
        assert result.returncode==code,(args,result.stderr[-120:])
        assert normal.read_bytes()==sample
    ini.write_text("[sites]\nLegacy\\pass=secret-marker\n")
    run(moved,"restart","First",2)
    print("PASS portable profiles, relocation, missing files, write errors and secret isolation")
