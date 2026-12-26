"""Run the registered service only inside the disposable test VM."""
import asyncio
import os
from pathlib import Path
import sys
from sync_servers import backend


async def wait(name):
    for _ in range(300):
        if (root/name).exists():
            return
        await asyncio.sleep(.05)
    raise AssertionError(name)


async def run():
    right=root/"right"
    right.mkdir()
    files=[root/"one.txt",root/"two.txt"]
    data=[os.urandom(7439),os.urandom(10004)]
    for p,content in zip(files,data):
        p.write_bytes(content)
    async with backend("sftp",root) as server:
        (root/"server").write_text(str(server.port)+"\n"+server.password)
        duplicate=root/"duplicates"/files[0].name
        duplicate.parent.mkdir()
        duplicate.write_bytes(data[1])
        driver=await asyncio.create_subprocess_exec(sys.argv[2],files[0],duplicate)
        assert await asyncio.wait_for(driver.wait(),48)==2
        assert not (root/"started").exists()
        print("PASS conflicting names rejected")
        for selection,marker in [(files[:1],"cancelled"),(files,"preview")]:
            driver=await asyncio.create_subprocess_exec(sys.argv[2],*selection)
            status=await asyncio.wait_for(driver.wait(),48)
            if status: await asyncio.sleep(3)
            assert status==0
            await wait(marker)
            assert not list(right.iterdir())
        for p in files:
            p.unlink()
        (root/"released").touch()
        await wait("complete")
        assert [p.read_bytes() for p in sorted(right.iterdir())]==data
        container=Path.home()/"Library/Containers/org.freescp.app.share/Data/tmp"
        assert container.is_dir() and not list(container.glob("*.freescpshare"))
        print("PASS share cancellation, two files after source exit and cleanup")


root=Path.cwd().resolve()/"profile"
assert root==Path("/private/tmp/fixture/profile")
root.mkdir()
(root/".sync-test").touch()
asyncio.run(run())
