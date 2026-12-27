"""Prepare test copies of trusted local bundles. Execute only in a disposable offline Tart guest."""
import hashlib,json,os,runpy,subprocess,sys,tarfile
from pathlib import Path

here=Path(__file__).resolve().parent
previous,candidate,old_plugin,plugin,out=map(lambda x:Path(x).resolve(),sys.argv[1:])
out.mkdir(parents=True,exist_ok=False)
def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()
packages={"previous":previous,"candidate":candidate}
for name,path in packages.items():
    original=digest(path)
    target=out/name
    target.mkdir()
    subprocess.run(["ditto","-x","-k",path,target],check=True)
    app=target/"FreeSCP.app"
    subprocess.run(["codesign","--verify","--deep","--strict",app],check=True)
    if name=="candidate":
        subprocess.run(["xcrun","stapler","validate",app],check=True,stdout=sys.stderr)
        subprocess.run(["spctl","--assess","--type","execute","--verbose=2",app],check=True)
        if original!=digest(path):
            raise ValueError("candidate changed during verification")
        verified=original
archive=out/"fixture.tgz"
with tarfile.open(archive,"w:gz",compresslevel=1) as tar:
    for name,path in packages.items():
        tar.add(path,arcname=name+".zip")
    tar.add(old_plugin,arcname="oldplugins/libqoffscreen.dylib")
    tar.add(plugin,arcname="plugins/libqoffscreen.dylib")
def exercise(guest,send):
    send(archive,"/tmp/freescp-qualification.tgz",digest(archive))
    script=here/"mac-guest.sh"
    send(script,"/tmp/guest.sh",digest(script))
    with (out/"probe").open("wb") as log:
        guest("/bin/bash","-ec","exec 2>&1; sudo -n /sbin/ifconfig en0 down; /bin/bash /tmp/guest.sh",stdout=log)
os.environ["TART_NO_AUTO_PRUNE"]="1"
runpy.run_path(str(here.parent/"macos-vm.py"))["run_vm"](out,exercise,600)
(out/"verification.json").write_text(json.dumps(dict(sha256=verified,signature=True,stapler=True,gatekeeper=True,probe=digest(out/"probe"))))
print(json.dumps({"archive":digest(archive),"probe":digest(out/"probe"),"plugin":digest(plugin),"old_plugin":digest(old_plugin)}))
