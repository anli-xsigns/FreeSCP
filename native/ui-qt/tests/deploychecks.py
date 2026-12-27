"""Health gates in a private HTTP fixture with three SFTP servers."""
import asyncio,tempfile
from pathlib import Path
from deploymulti import run

async def exercise(root):
    calls=[]
    async def handle(reader,writer):
        try:
            request=await reader.readuntil(b"\r\n\r\n")
            method,path,_=request.split(b" ",2)
            calls.append((method,path))
            if path==b"/slow":
                await asyncio.sleep(3)
            status={b"/ok":200,b"/redirect":302,b"/fail":503}.get(path,500)
            writer.write(f"HTTP/1.1 {status} Test\r\nLocation: /forbidden\r\nContent-Length: 0\r\nConnection: close\r\n\r\n".encode())
            await writer.drain()
        finally:
            writer.close()
    async with await asyncio.start_server(handle,"127.0.0.1",0) as server:
        await run(root,f"http://127.0.0.1:{server.sockets[0].getsockname()[1]}")
    assert len(calls)==10 and all(method==b"HEAD" and path!=b"/forbidden" for method,path in calls),calls
    print("PASS HTTP method, count and redirect policy")

with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(exercise(Path(tmp).resolve()))
