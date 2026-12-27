"""Run only in the disposable runtime container, offline and without mounts."""
import hashlib,json,os,platform,shutil,subprocess as sp,tempfile
from pathlib import Path

def check(condition,reason):
    if not condition:
        raise RuntimeError(reason)

check(Path("/.dockerenv").exists() and os.getuid()!=0,"use the disposable guest")
check(not any(shutil.which(cmd) for cmd in ("gcc","cmake","qmake","git")),"development tools present")
manifest=json.loads(Path("/tmp/inputs.json").read_text())
check(platform.machine()==manifest["arch"],"wrong architecture")
home=Path(tempfile.mkdtemp())
os.chdir(home)
env=dict(HOME=str(home),PATH="/usr/bin:/bin",WINSCP_SETTINGS_ORG="Qualification",FREESCP_KEYCHAIN="off",
         QT_QPA_PLATFORM="offscreen",WINSCP_QUERY_ANSWER="Connect Once",FREESCP_LANGUAGE="en_US")
config=home/".config/Qualification/WinSCP.conf"
config.parent.mkdir(parents=True)
config.write_text("[sites]\nTest\\host=127.0.0.1\n[qualification]\nkeep=42\n")
foreign=home/".config/mimeapps.list"
foreign.write_text("[Default Applications]\ninode/directory=other.desktop;\n")
target=home/"FreeSCP.AppImage"
entry=home/".local/share/applications/FreeSCP.desktop"
entry.parent.mkdir(parents=True)
def install(data,record):
    if hashlib.sha256(data).hexdigest()!=record["sha256"]: return False
    stage=home/"incoming"
    stage.write_bytes(data)
    stage.chmod(0o700)
    stage.replace(target)
    return True

def run(*args,**extra):
    launcher=["/usr/bin/qemu-x86_64-static"] if shutil.which("qemu-x86_64-static") else []
    result=sp.run([*launcher,str(target),"--appimage-extract-and-run",*args],env={**env,**extra},capture_output=True,timeout=90)
    if result.returncode:
        print("exit",result.returncode,result.stderr.decode(errors="replace")[-400:],flush=True)
        raise RuntimeError("packaged command failed")
    return result.stdout+result.stderr if extra else result.stdout

def preserved():
    check("keep=42" in config.read_text() and "Test\\host=127.0.0.1" in config.read_text(),"settings lost")
    check("other.desktop" in foreign.read_text(),"foreign association lost")

records=[]
for phase in ("previous","candidate","rollback"):
    key="previous" if phase=="rollback" else phase
    item=manifest[key]
    data=Path("/tmp/"+key).read_bytes()
    if phase=="candidate":
        before=target.read_bytes()
        check(not install(data[:-1],item) and target.read_bytes()==before,"corrupted package installed")
    check(install(data,item),"artifact checksum")
    if phase=="previous":
        entry.write_text("[Desktop Entry]\nType=Application\nName=FreeSCP\nExec="+str(target)+"\n")
    version=json.loads(run("--version","--json"))
    print(phase,version,flush=True)
    check(version["status"]=="version" and version["version"] and version["channel"] and version["build"],"version")
    check(json.loads(run("--check-profile","Test","--json"))["status"]=="ready","profile")
    check(b"--upload" in run("--help"),"help")
    if phase=="candidate":
        check(b"PASS guide" in run(WINSCP_UITEST="guide-check"),"packaged guide")
        password=Path("/tmp/login").read_text().strip()
        run(WINSCP_SHOT=str(home/"launch.png"),WINSCP_AUTOCONNECT="127.0.0.1:2222:fixture:"+password+":sftp",WINSCP_AUTOXFER="sample")
        check((home/"launch.png").stat().st_size>0 and Path("/tmp/dlq/sample").read_bytes()==b"test bytes\n","SFTP transfer")
    preserved()
    records.append(dict(**item,phase=phase,reported=version))
check(records[0]["reported"]==records[-1]["reported"],"rollback mismatch")
entry.unlink()
target.unlink()
preserved()
check(not target.exists() and not entry.exists(),"uninstall")
print(json.dumps(dict(platform=platform.machine(),records=records,fixture=True,checks="install profile settings digest rejection upgrade login SFTP help guide rollback removal".split())),flush=True)
