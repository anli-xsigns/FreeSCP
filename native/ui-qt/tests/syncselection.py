"""Exercise transient panel selection through real offscreen sync dialogs."""
import asyncio
from pathlib import Path
import sys
import tempfile

sys.argv.append("sftp")
from sync_e2e import Session, backend, put, tree


async def run(mode, action):
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp).resolve()
        (root/".sync-test").touch()
        async with backend("sftp",root) as server:
            s=Session(server)
            s.fresh_dirs()
            src,dst=(s.left,s.right) if mode!=1 else (s.right,s.left)
            for name in ("one","one-more","folder/one","folder/data","folder/x.tmp","other/one"):
                put(src/name)
            put(dst/"protected",b"keep")
            put(dst/"old",b"obsolete")
            (dst/"folder").mkdir()
            a,b=tree(src),tree(dst)
            first=["one","folder"]
            second=["folder","old"]
            if action=="empty":
                first,second=[],[]
            if action in ("single","stale-selection","missing-selection"):
                first,second=["one"],[]
            marked,other=(first,second) if mode!=1 else (second,first)
            mirror=action=="mirror"
            result=await s.dialog(mode=mode,action=action,delete=mirror,confirm=mirror,
                                  masks="*.tmp",marked=marked,other=other)
            if action=="missing-selection":
                del a["one"]
            elif action not in ("empty","stale-selection"):
                b["one"]=a["one"]
                if action!="single":
                    for name in ("folder/data","folder/one"):
                        b[name]=a[name]
                if mirror:
                    del b["old"]
                if mode==2:
                    a["old"]=b["old"]
                rows=[row[1] for row in result["rows"]]
                assert len(rows)==len(set(rows)) and set(rows)<=set(first+second+["folder/data","folder/one"]),rows
            assert tree(src)==a and tree(dst)==b,(tree(src),a,tree(dst),b)
            print("PASS",mode,action,flush=True)


async def main():
    await run(0,"empty")
    await run(0,"single")
    await run(0,"stale-selection")
    await run(0,"missing-selection")
    for mode in (0,1,2):
        await run(mode,"mirror" if mode!=2 else "both")


asyncio.run(main())
