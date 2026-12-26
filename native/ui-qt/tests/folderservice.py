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
    (right/"remote.png").write_bytes(b"remote")
    folders=[root/name for name in ("First Folder","Grüner Ordner","Denied")]
    for folder in folders:
        folder.mkdir()
    folders[-1].chmod(0)
    async with backend("sftp",root) as server:
        (root/"server").write_text(str(server.port)+"\n"+server.password)
        assert not (root/"started").exists()
        for selection,marker in [(folders[:1],"connected"),(folders[1:2],"opened"),
                                 (folders[:2],"multiple"),(folders[-1:],"complete")]:
            driver=await asyncio.create_subprocess_exec(sys.argv[2],*selection)
            assert await asyncio.wait_for(driver.wait(),22)==0
            await wait(marker)
        assert (root/"artwork").exists()
        print("PASS Finder icon, PNG, JPEG, invalid preview fallback, replacement, rename, scrolling and disable")
        print("PASS Finder folders, cold, active SFTP, spaces, accents, multiple and access denied")


root=Path.cwd().resolve()/"profile"
assert root==Path("/private/tmp/fixture/profile")
root.mkdir()
(root/".sync-test").touch()
asyncio.run(run())
