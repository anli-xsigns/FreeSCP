"""Real CLI subprocesses against a disposable, loopback-only SFTP fixture."""
import asyncio
import json
import hashlib
import os
from pathlib import Path
import signal
import sys
import tempfile
from sync_servers import backend


async def exercise(root, server):
    exe = Path(sys.argv[1]).resolve()
    env = dict(PATH=os.environ["PATH"], HOME=str(root), CFFIXED_USER_HOME=str(root),
               XDG_CONFIG_HOME=str(root), SYNC_ROOT=str(root), WINSCP_SETTINGS_ORG="TransferCli",
               QT_QPA_PLATFORM="offscreen", FREESCP_KEYCHAIN="off")
    (root / ".sync-test").touch()
    store = root / "TransferCli/WinSCP.ini"
    store.parent.mkdir()
    store.write_text("[sites]\nSite\\host=127.0.0.1\nSite\\user=test\n"
                     f"Site\\port={server.port}\nSite\\pass={server.password}\n")
    right = root / "right"
    tree = root / "-source ä"
    tree.mkdir()
    (tree / "-empty").mkdir()
    (tree / "nested").mkdir()
    data = bytes(range(256))*10
    (tree / "nested/-item 雪").write_bytes(data)
    (tree / "file").write_bytes(b"xyz")

    async def call(*args, code=0, cancel=False):
        p = await asyncio.create_subprocess_exec(exe, *args, "--json", cwd=root, env=env,
                                                stdout=-1, stderr=-1)
        if cancel:
            server.audit = lambda op, path: p.send_signal(signal.SIGINT) if op=="open" else None
        try:
            out, err = await asyncio.wait_for(p.communicate(), 24)
        except asyncio.TimeoutError:
            p.kill()
            await p.wait()
            raise
        if cancel:
            del server.audit
        assert server.password.encode() not in out+err
        assert p.returncode == code, (code, p.returncode, out[:240], err[:180])
        body = json.loads(out)
        assert body["code"] == code
        return body

    upload = ["--upload", "Site", tree.name, "/-remote ä"]
    down = ["--download", "Site", "/-remote ä", "-local"]
    initial = store.read_bytes()
    view = await call(*upload)
    assert view["direction"]=="upload" and view["profile"]=="Site" and view["conflict"]=="fail"
    assert view["target"]==upload[-1] and view["source"]==str(tree)
    assert store.read_bytes()==initial and not server.operations and not list(right.iterdir())
    await call(*upload, "--execute", "--unknown", code=2)
    store.write_bytes(initial+b"\n[security]\nlocked=true\n")
    await call(*upload, "--execute", code=5)
    store.write_bytes(initial)
    assert (await call(*upload, "--execute", code=7))["status"]=="untrusted"
    assert not list(right.iterdir())
    # Accept the ephemeral test host in the disposable engine store only.
    seed = await asyncio.create_subprocess_exec(exe.parent/"freescp-bridge-cli",
        "user=test", "host=127.0.0.1", f"port={server.port}", "--", "ls", cwd=root,
        env=env, stdout=-3, stderr=-3)
    await asyncio.wait_for(seed.wait(), 12)
    # Resolve the same endpoint identity the UI saves with a named sync pair.
    site_id = "14fb1561-f0db-4d46-9baf-edf45ebf1f83"
    pair_id = "90637b93-94a7-43d4-809f-4ff7762d5b52"
    endpoint = json.dumps(["SFTP","127.0.0.1",server.port,"test",False],separators=(",",":"))
    digest = hashlib.sha256(endpoint.encode()).hexdigest()
    (root/"sync").mkdir()
    (right/"sync").mkdir()
    (root/"sync/report").write_bytes(data)
    with store.open("a") as profile:
        profile.write(f"Site\\siteId={site_id}\n[syncProfiles]\n")
        for field,value in dict(name="Pair",refs=f"local, sync/sites/{site_id}@sync/connections/{digest}",
                                left=root/"sync",right="/sync",direction=0).items():
            profile.write(f"{pair_id}\\{field}={value}\n")
    plan = await call("--sync","Pair")
    assert plan["changes"] and not (right/"sync/report").exists()
    assert (await call("--sync","Pair","--execute",plan["plan"]))["status"]=="changed"
    assert (right/"sync/report").read_bytes()==data
    assert not (await call("--sync","Pair"))["changes"]
    (root/"sync/a").write_bytes(data)
    (root/"sync/blocked").write_bytes(data)
    partial_plan = await call("--sync","Pair")
    server.deny_fixture=True
    (root/".deny").touch()
    partial=await call("--sync","Pair","--execute",partial_plan["plan"],code=11)
    assert partial["status"]=="partial" and (right/"sync/a").read_bytes()==data
    assert not (right/"sync/blocked").exists()
    (root/".deny").unlink()
    await call("--sync","Pair",cancel=True,code=10)
    print("PASS saved local/SFTP synchronization, preview, execution, repeat, partial failure and cancellation")
    assert (await call(*upload,"--execute"))["bytes"]==len(data)+3
    assert (await call(*down,"--execute"))["bytes"]==len(data)+3
    for path in (right/"-remote ä",root/"-local"):
        assert (path/"-empty").is_dir()
        assert (path/"nested/-item 雪").read_bytes()==data
        assert (path/"file").read_bytes()==b"xyz"
    (tree/"file").write_bytes(b"changed")
    for job in (upload,down):
        await call(*job,"--execute",code=8)
    assert (right/"-remote ä/file").read_bytes()==b"xyz"
    await call(*upload,"--overwrite","--execute")
    assert (right/"-remote ä/file").read_bytes()==b"changed"
    await call(*down,"--overwrite","--execute")
    assert (root/"-local/file").read_bytes()==b"changed"
    direct = ["--upload","Site",str(tree/"file"),"/-renamed 雪.txt","--execute"]
    assert (await call(*direct))["bytes"]==7
    assert (right/"-renamed 雪.txt").read_bytes()==b"changed"
    (tree/"file").write_bytes(b"new")
    await call(*direct,code=8)
    assert (right/"-renamed 雪.txt").read_bytes()==b"changed"
    await call("--download","Site","/-renamed 雪.txt","-other filename","--execute")
    assert (root/"-other filename").read_bytes()==b"changed"
    (root/"link").symlink_to(root/"-other filename")
    await call("--download","Site","/-renamed 雪.txt","link","--execute","--overwrite",code=8)
    assert (root/"link").is_symlink()
    (right/"data").mkdir()
    (right/"data/a").write_bytes(data)
    (right/"data/blocked").write_bytes(data)
    server.deny_fixture=True
    (root/".deny").touch()
    incomplete = await call("--download","Site","/data","partial","--execute",code=9)
    assert incomplete["bytes"]==len(data) and not (root/"partial/blocked").exists()
    (right/"drop").write_bytes(data*600)
    server.disconnect_fixture=True
    await call("--download","Site","/drop","offline","--execute",code=9)
    assert not (root/"offline").exists()
    server.disconnect_fixture=False
    await call("--download","Site","/drop","cancelled","--execute",code=10,cancel=True)
    assert not (root/"cancelled").exists()
    inspect = await asyncio.create_subprocess_exec(exe,"--schedule-tick","--json",cwd=root,
                                                   env=dict(env, TEST_AGENT="runs"),stdout=-1,stderr=-1)
    report,errors=await asyncio.wait_for(inspect.communicate(),12)
    assert inspect.returncode==0 and server.password.encode() not in report+errors
    rows=json.loads(report)["events"]
    assert len({r["id"] for r in rows})==len(rows)
    assert all(r["source"]=="cli" and r["end"]>=r["start"] for r in rows)
    assert any(r["kind"]=="upload" and r["bytes"]==7 and r["status"]=="completed" for r in rows)
    assert any(r["kind"]=="sync" and r["logs"] and r["status"]=="partial" for r in rows)
    assert any(r["status"]=="cancelled" for r in rows)
    for path in root.rglob("*.log"):
        assert server.password.encode() not in path.read_bytes()
    print("PASS CLI preview, trust, locks, recursive SFTP, conflicts, byte totals, partial errors, loss and cancellation")


async def main():
    with tempfile.TemporaryDirectory() as directory:
        root=Path(directory).resolve()
        (root/"right").mkdir()
        async with backend("sftp",root) as server:
            await exercise(root,server)


asyncio.run(main())
