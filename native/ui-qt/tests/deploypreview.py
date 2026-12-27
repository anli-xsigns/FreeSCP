"""Exercise preview decisions against an isolated SFTP tree."""
import asyncio,os,sys,tempfile
from pathlib import Path
from sync_servers import backend

async def exercise(root):
    (root/".sync-test").touch()
    src=root/"project"
    dst=root/"right"/"target"
    (src/"nested").mkdir(parents=True)
    dst.mkdir(parents=True)
    for d in (src,dst):
        (d/"same").write_bytes(b"same")
        (d/"excluded.skip").write_bytes(d.name.encode())
    (src/"Case").write_bytes(b"new")
    (dst/"case").write_bytes(b"keep")
    (src/"new").write_bytes(b"not selected")
    (src/"nested"/"binary").write_bytes(b"\x00\xff")
    (src/"link").symlink_to("same")
    (src/"changed").write_text("new")
    (dst/"changed").write_text("old")
    (dst/"obsolete").write_bytes(b"gone")
    async with backend("sftp",root) as server:
        server.edit_fixture=True
        env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),SYNC_ROOT=str(root),
            FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",WINSCP_UITEST="deploy-preview-test|"+os.getenv("PREVIEW_MODE","run"),
            DASH_SHOT=os.getenv("DASH_SHOT",""),WINSCP_QUERY_ANSWER="Connect Once",
            TEST_PASS=server.password,TEST_PORT=str(server.port))
        proc=await asyncio.create_subprocess_exec(sys.argv[1],env=env,stdout=-1,stderr=-2)
        try:
            out,_=await asyncio.wait_for(proc.communicate(),80)
        finally:
            if proc.returncode is None:
                proc.kill()
                await proc.wait()
        assert server.password.encode() not in out
        for line in out.decode().splitlines():
            if line.startswith("PASS "):
                print(line)
        if proc.returncode:
            print(out.decode()[-750:],flush=True)
        assert proc.returncode==0 and b"PASS" in out
    if os.getenv("PREVIEW_MODE")=="rollback":
        assert {str(f.relative_to(dst)):f.read_bytes() for f in dst.rglob("*") if f.is_file()}=={
            "same":b"same","excluded.skip":b"target","case":b"keep","changed":b"OLD","obsolete":b"gone"}
        env["WINSCP_UITEST"]="deploy-history-test|actual"
        app=await asyncio.create_subprocess_exec(sys.argv[1],env=env,stdout=-1,stderr=-2)
        output,_=await asyncio.wait_for(app.communicate(),30)
        assert server.password.encode() not in output
        print(output.decode()[-180:])
        assert app.returncode==0 and b"PASS" in output
        print("PASS restored inventory")
        return
    assert {str(f.relative_to(dst)):f.read_bytes() for f in dst.rglob("*") if f.is_file()}=={
        "same":b"same","excluded.skip":b"target","case":b"keep","changed":b"NEW","nested/binary":b"\x00\xff"}
    print("PASS SFTP preview, cancellation, drift, protection, explicit deletion and exact inventory")

with tempfile.TemporaryDirectory() as temp:
    asyncio.run(exercise(Path(temp).resolve()))
