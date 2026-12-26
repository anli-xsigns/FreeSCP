"""Run the registered service only inside the disposable test VM."""
import asyncio
import os
from pathlib import Path
import sys
import subprocess
from sync_servers import backend


async def wait(name):
    for _ in range(300):
        if (root/name).exists():
            return
        await asyncio.sleep(.05)
    raise AssertionError(name)


async def run():
    app=Path(sys.argv[1]).parents[2]
    subprocess.run(["/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister","-f",app],check=True)
    subprocess.run(["/System/Library/CoreServices/pbs","-update"])
    right=root/"right"
    right.mkdir()
    (right/"existing.txt").write_text("keep")
    folder=root/"folder"
    folder.mkdir()
    (folder/"inner.txt").write_text("child")
    files=[root/"one.txt",folder,root/"existing.txt",root/"unreadable"]
    for p in (files[0],files[2],files[3]):
        p.write_text("sample")
    files[3].chmod(0)
    async with backend("sftp",root) as server:
        (root/"server").write_text(str(server.port)+"\n"+server.password)
        await asyncio.sleep(1)
        assert not (root/"started").exists()
        for selection,marker in [(files[:1],"cancelled"),(files,"complete")]:
            driver=await asyncio.create_subprocess_exec(sys.argv[2],*selection)
            assert await asyncio.wait_for(driver.wait(),24)==0
            await wait(marker)
            if marker=="cancelled":
                assert list(right.iterdir())==[right/"existing.txt"]
        assert (root/"conflict").exists()
        assert (right/"one.txt").read_text()=="sample"
        assert (right/"folder/inner.txt").read_text()=="child"
        assert (right/"existing.txt").read_text()=="keep"
        assert not (right/"unreadable").exists()
        print("PASS registered service cold and warm, cancel, conflict, unreadable and nested upload")


root=Path.cwd().resolve()/"profile"
assert root==Path("/private/tmp/fixture/profile")
root.mkdir()
(root/".sync-test").touch()
asyncio.run(run())
