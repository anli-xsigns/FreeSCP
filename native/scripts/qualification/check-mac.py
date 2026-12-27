"""Prepare test copies of trusted local bundles. Execute only in a disposable offline Tart guest."""
import hashlib,json,os,runpy,subprocess,sys,tarfile
from pathlib import Path

here=Path(__file__).resolve().parent
previous,candidate,plugin,out=map(lambda x:Path(x).resolve(),sys.argv[1:])
out.mkdir(parents=True,exist_ok=False)
def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()
archive=out/"fixture.tgz"
with tarfile.open(archive,"w:gz",compresslevel=1) as tar:
    for name,bundle in (("previous",previous),("candidate",candidate)):
        subprocess.run(["codesign","--verify","--deep","--strict",str(bundle)],check=True)
        tar.add(bundle,arcname=name+".app")
    tar.add(plugin,arcname="plugins/libqoffscreen.dylib")
def exercise(guest,send):
    send(archive,"/tmp/freescp-qualification.tgz",digest(archive))
    script=here/"mac-guest.sh"
    send(script,"/tmp/guest.sh",digest(script))
    with (out/"probe").open("wb") as log:
        guest("/bin/bash","-ec","exec 2>&1; sudo -n /sbin/ifconfig en0 down; /bin/bash /tmp/guest.sh",stdout=log)
os.environ["TART_NO_AUTO_PRUNE"]="1"
runpy.run_path(str(here.parent/"macos-vm.py"))["run_vm"](out,exercise,600)
print(json.dumps({"archive":digest(archive),"probe":digest(out/"probe"),"plugin":digest(plugin)}))
