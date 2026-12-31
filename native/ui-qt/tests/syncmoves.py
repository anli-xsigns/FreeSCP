"""Run real, interactive preview decisions on disposable SFTP targets."""
import asyncio
from pathlib import Path
import sys
import tempfile

sys.argv.append("sftp")
from sync_e2e import Session, backend, put, WINTER


async def run(mode, action, pairs=1, take=1):
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp).resolve()
        (root/".sync-test").touch()
        async with backend("sftp",root) as server:
            session=Session(server)
            session.fresh_dirs()
            src,dst=(session.left,session.right) if not mode else (session.right,session.left)
            for folder in (src,dst):
                for sub in ("alt","neu","zweite"):
                    (folder/sub).mkdir()
            put(src/"neu/Bild.jpg")
            put(dst/"alt/Bild.jpg",stamp=WINTER if pairs else WINTER-86400)
            if action=="move-error":
                put(src/"neu/Z.jpg")
                put(dst/"alt/Z.jpg")
            if pairs==2 and take==1:
                put(dst/"zweite/Bild.jpg")
            selected={}
            if action=="move-ok":
                put(dst/"zweite/Bild.jpg")
                selected=dict(marked=["alt","neu"])
            server.moves=[]
            events=[]
            server.audit=lambda op,path: events.append((op,path))
            await session.dialog(action=action,mode=mode,delete=True,pairs=pairs,take=take,
                                 confirm=action not in ("move-cancel","move-none"),**selected)
            if selected:
                assert (dst/"zweite/Bild.jpg").read_bytes()==b"original"
            assert not events,events
            assert len(server.moves)==(take if mode==0 and action in ("move-ok","move-error") else 0),server.moves
            if action in ("move-ok","move-error"):
                assert not (dst/"alt/Bild.jpg").exists()
                assert (dst/"neu/Bild.jpg").read_bytes()==(src/"neu/Bild.jpg").read_bytes()
                if action=="move-error":
                    assert (dst/"alt/Z.jpg").read_bytes()==b"original"
            else:
                assert (dst/"alt/Bild.jpg").read_bytes()==b"original"
                if action=="move-conflict":
                    assert (dst/"neu/Bild.jpg").read_bytes()==b"new"
            print("PASS",mode,action,pairs,flush=True)


async def main():
    for mode in (0,1):
        await run(mode,"move-ok")
    await run(0,"move-none",0)
    await run(0,"move-cancel",2)
    await run(1,"move-conflict")
    await run(0,"move-error",2,2)


asyncio.run(main())
