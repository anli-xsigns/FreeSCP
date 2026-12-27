"""Validate previously downloaded fork artifact metadata and archives, then run isolated tests."""
import hashlib,json,subprocess as sp,sys,tempfile,zipfile
from pathlib import Path

here=Path(__file__).resolve().parent
folder=Path(sys.argv[1]).resolve()
arch=sys.argv[2]
emulated="--qemu" in sys.argv[7:]
platform={"aarch64":"arm64","x86_64":"amd64"}[arch]
def docker(*args):
    return sp.check_output(["docker",*args],text=True).strip()
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    manifest={"arch":arch}
    for key,artifact,commit in (("previous",sys.argv[3],sys.argv[4]),("candidate",sys.argv[5],sys.argv[6])):
        meta=json.loads((folder/(artifact+".json")).read_text())
        archive=folder/(artifact+".zip")
        run=meta["workflow_run"]
        name="FreeSCP-Linux-"+arch
        if (meta["url"]!="https://api.github.com/repos/anli-xsigns/FreeSCP/actions/artifacts/"+artifact or
            run["repository_id"]!=1507551131 or run["head_repository_id"]!=run["repository_id"] or run["head_sha"]!=commit or
            meta["name"]!=name or meta["digest"]!="sha256:"+hashlib.sha256(archive.read_bytes()).hexdigest()):
            raise ValueError("artifact provenance")
        with zipfile.ZipFile(archive) as z:
            member,=[p for p in z.infolist() if Path(p.filename).name==name+".AppImage"]
            if member.file_size>512*1024**2: raise ValueError("unexpected size")
            data=z.read(member)
        manifest[key]=dict(commit=commit,artifact=artifact,run=run["id"],archive=meta["digest"],sha256=hashlib.sha256(data).hexdigest())
        (root/key).write_bytes(data)
    (root/"inputs.json").write_text(json.dumps(manifest))
    cid=docker("create","--network","none","--platform","linux/"+platform,"--cpus","2","--memory","2g","freescp-runtime:199-"+("emulated" if emulated else platform),"sh","/tmp/guest.sh")
    try:
        for file in [*root.iterdir(),here/"linux.py",here/"guest.sh"]:
            if file.parent==root: file.chmod(0o644)
            docker("cp",str(file),cid+":/tmp/"+file.name)
        sp.run(["docker","start","-a",cid],check=True,timeout=480)
        if docker("inspect","--format","{{.State.ExitCode}}",cid)!="0": raise RuntimeError("test failed")
    finally:
        docker("rm","-f",cid)
