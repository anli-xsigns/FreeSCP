"""Interoperability on an ephemeral SFTP server, using the fork's reference."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
import unicodedata
from sync_servers import backend
import winscp_reference as ref


async def run(root):
    left,right,out=[root/x for x in ("left","right","out")]
    for p in (left,right,out):
        p.mkdir()
    (root/".sync-test").touch()
    key=os.urandom(32)
    (root/"fixture").write_text(key.hex())
    (root/"fixture").chmod(0o600)
    samples={"Grün.txt":b"unique clear file contents","zero":b"","queued":os.urandom(180000)}
    for name,data in samples.items():
        (left/name).write_bytes(data)
    (left/"plain").write_bytes(b"replacement")
    (right/"plain").write_bytes(b"untouched")
    reference={"Vorlage.txt":b"from reference","leer":b""}
    for name,data in reference.items():
        salt=os.urandom(16)
        (right/ref.stored_name(key,name)).write_bytes(ref.MAGIC+salt+ref.ctr(key,salt,data) if data else b"")
    async with backend("sftp",root) as server:
        async def check(phase):
            env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),
                     FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),
                     FREESCP_LOG_DIR=str(root/"logs"),WINSCP_QUERY_ANSWER="Connect Once",
                     WINSCP_UITEST="file-key|"+phase,SYNC_PASSWORD=server.password,SYNC_PORT=str(server.port))
            proc=await asyncio.create_subprocess_exec(sys.argv[1],env=env,stdout=-1,stderr=-2)
            try:
                log=(await asyncio.wait_for(proc.communicate(),45))[0]
            finally:
                if proc.returncode is None:
                    proc.kill()
                    await proc.wait()
            assert key.hex().encode() not in log.lower()
            if proc.returncode:
                print(log.decode(errors="replace")[-580:])
                raise RuntimeError(phase)
            print("PASS",phase,flush=True)

        await check("save")
        await check("write")
        files={unicodedata.normalize("NFC",name):Path(path) for path,name,encrypted in ref.entries(key,right) if encrypted}
        for name,data in samples.items():
            assert name in files and ref.contents(key,files[name])==data,name
            assert not (right/name).exists()
            if data:
                assert data not in files[name].read_bytes()
        await check("read")
        for name,data in {**reference,**samples,"plain":b"untouched"}.items():
            assert (out/name).read_bytes()==data,name
        await check("cancel")
        assert (right/"plain").read_bytes()==b"untouched"
        await check("confirm")
        assert (right/"plain").read_bytes()==b"replacement"
        (right/ref.stored_name(key,"broken")).write_bytes(b"bad header"*10)
        (out/"broken").write_bytes(b"original")
        await check("corrupt")
        assert (out/"broken").read_bytes()==b"original"
        assert not list(out.glob(".freescp-download-*"))
        for folder in ("logs","settings"):
            for file in (root/folder).rglob("*"):
                if file.is_file():
                    assert key.hex().encode() not in file.read_bytes().lower()
        print("PASS WinSCP reference in both directions, empty, Unicode, parallel transfers and mixed directory")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
