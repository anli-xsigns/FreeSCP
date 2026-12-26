"""Exercise saved shortcuts inside the disposable macOS guest only."""
import asyncio
import os
from pathlib import Path
import sys
from sync_servers import backend

root=Path.cwd().resolve()/"profile"
assert root==Path("/private/tmp/fixture/profile")


async def wait(name):
    for _ in range(300):
        if (root/name).exists():
            return
        await asyncio.sleep(.05)
    raise AssertionError(name)


async def command(*args,timeout=40,error=False):
    with (root/"stdout").open("wb") as stream:
        proc=await asyncio.create_subprocess_exec(*args,stdin=asyncio.subprocess.DEVNULL,stdout=stream,stderr=asyncio.subprocess.STDOUT)
        if args[:2]==("shortcuts","run") and not error:
            expected="Handed off to FreeSCP" if args[2]=="OpenFixture" else "Cancelled"
            confirm=await asyncio.create_subprocess_exec(sys.argv[2],args[2],expected)
            assert await confirm.wait()==0
        await asyncio.wait_for(proc.wait(),timeout if args[0]!="shortcuts" else 15)
    result=(root/"stdout").read_text().strip()
    print(args[0],proc.returncode,result[:350],flush=True)
    assert bool(proc.returncode)==error
    return result


async def run():
    root.mkdir()
    (root/".sync-test").touch()
    for folder in ["left","right","target"]:
        (root/folder).mkdir()
    (root/"left/example").write_bytes(b"test")
    (root/"file.txt").write_bytes(os.urandom(70))
    async with backend("sftp",root) as server:
        (root/"server").write_text(str(server.port)+"\n"+server.password)
        await command("open","FreeSCP.app")
        await wait("initialized")
        await command("open","-a","Shortcuts")
        await asyncio.sleep(4)
        await command(sys.argv[2],timeout=70)
        saved=await command("shortcuts","list")
        for name in ["OpenFixture","UploadFixture","SyncFixture"]:
            assert name in saved
        (root/"quit").touch()
        await asyncio.sleep(3)
        await command("pgrep","-x","winscp-qt",error=True)
        (root/"quit").unlink()
        for name,marker in [("OpenFixture","connected"),("UploadFixture","upload"),("SyncFixture","sync")]:
            out=await command("shortcuts","run",name)
            assert ("Handed off" if marker=="connected" else "Cancelled") in out
            await wait(marker)
        (root/"forget").touch()
        await wait("deleted")
        assert "missing" in await command("shortcuts","run","SyncFixture",error=True)
        (root/"lock").touch()
        await wait("locked")
        assert "Unlock" in await command("shortcuts","run","OpenFixture",error=True)
        assert not (root/"unexpected").exists()
        assert not list((root/"right").iterdir()) and not list((root/"target").iterdir())
        (root/"quit").touch()
        print("PASS saved shortcuts after restart, cancelled previews, deleted profile and lock")


asyncio.run(run())
