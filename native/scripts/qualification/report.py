"""Check the complete local evidence set. Never signs, uploads or releases anything."""
import hashlib,json,re,sys,tarfile
from pathlib import Path

def check(condition,why):
    if not condition: raise ValueError(why)

def report(folder,archive,probe,old,new):
    for commit in (old,new):
        check(re.fullmatch("[0-9a-f]{40}",commit),"full build commits required")
    check(old!=new,"identical test packages")
    records=[]
    failures=[]
    for arch in ("aarch64","x86_64"):
        obj=json.loads((folder/(arch+".log")).read_text().strip().splitlines()[-1])
        check(obj["platform"]==arch and obj["fixture"] is True,"wrong Linux fixture")
        check(set(obj["checks"])==set("install profile settings digest rejection upgrade login SFTP help guide rollback removal".split()),"missing test")
        phases=obj["records"]
        check([r["phase"] for r in phases]==["previous","candidate","rollback"],"missing package phase")
        check(phases[0]["sha256"]==phases[2]["sha256"] and phases[0]["reported"]==phases[2]["reported"],"rollback mismatch")
        for item,commit in zip(phases,(old,new,old)):
            check(re.fullmatch("[0-9a-f]{64}",item["sha256"]) and item["run"] and item["artifact"],"missing artifact")
            check(item["reported"]["revision"]==commit[:12],"unexpected revision")
            records.append(dict(item,platform=arch,source=commit))
    raw=probe.read_text().splitlines()
    check(raw[-1]=="PASS fixture install, update, rollback and removal","missing macOS completion")
    for label in ("PASS guide","PASS login and SFTP","PASS damaged copy rejected"):
        check(label in raw,label)
    versions=[json.loads(line) for line in raw if line.startswith("{")]
    check(len(versions)>=4 and versions[0]==versions[-1] and all(v==versions[1] for v in versions[2:-1]),"inconsistent macOS builds")
    if "ticket valid" not in raw or "NO ticket proof" in raw: failures.append("missing notarization")
    if "NO Intel runtime" in raw or len(versions)!=5: failures.append("missing Intel runtime")
    with tarfile.open(archive) as tar:
        for name,version,commit in zip(("previous","candidate"),versions,(old,new)):
            check(version["revision"]==commit[:12],"unexpected macOS revision")
            binary=tar.extractfile(name+".app/Contents/MacOS/winscp-qt")
            records.append(dict(phase=name,platform="macOS universal",reported=version,source=commit,
                                executable_sha256=hashlib.sha256(binary.read()).hexdigest()))
    for row in records:
        version=row["reported"]
        check(version["status"]=="version" and version["code"]==0 and int(version["build"])>0 and
              version["version"] and version["channel"],"incomplete version")
    check(len({(r["reported"]["channel"],r["reported"]["version"]) for r in records if r["phase"]=="candidate"})==1,"mixed candidates")
    return dict(result="BLOCKED" if failures else "TESTS_PASSED",failures=failures,records=records,
                mac_fixture_sha256=hashlib.sha256(archive.read_bytes()).hexdigest(),release=False)

if __name__=="__main__":
    try:
        result=report(*map(Path,sys.argv[1:4]),*sys.argv[4:])
    except (OSError,ValueError,KeyError,TypeError,IndexError,tarfile.TarError) as exc:
        result=dict(result="BLOCKED",failures=[str(exc)],release=False)
    print(json.dumps(result,indent=2))
    sys.exit(0 if result["result"]=="TESTS_PASSED" else 1)
