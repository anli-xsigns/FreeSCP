"""Exercise real OpenSSH clients over three private loopback proxy protocols."""
from terminal import run,asyncio,Path,tempfile,sys,secrets
import base64,re,subprocess

async def check(env,target,jump,events):
    secret=secrets.token_hex(14)
    log=[]
    active=set()
    failures=[]
    async def proxy(r,w):
        active.add(w)
        remote=None
        try:
            version=(await r.readexactly(1))[0]
            if version==4:
                buf=await r.readexactly(7)
                port=int.from_bytes(buf[1:3],"big")
                assert buf[0]==1 and buf[3:]==bytes([127,0,0,1])
                assert await r.readuntil(b"\0")==b"test\0"
                reply=bytes([0,90])+bytes(6)
                name="SOCKS4"
            elif version==5:
                count=(await r.readexactly(1))[0]
                assert 2 in await r.readexactly(count)
                w.write(bytes([5,2]))
                assert await r.readexactly(2)==bytes([1,4]) and await r.readexactly(4)==b"test"
                size=(await r.readexactly(1))[0]
                if await r.readexactly(size)!=secret.encode():
                    log.append(("denied",0))
                    w.write(bytes([1,1]))
                    return
                w.write(bytes([1,0]))
                req=await r.readexactly(10)
                assert req[:8]==bytes([5,1,0,1,127,0,0,1])
                port=int.from_bytes(req[-2:],"big")
                reply=bytes([5,0,0,1])+bytes(6)
                name="SOCKS5"
            else:
                req=b"C"+await r.readuntil(b"\r\n\r\n")
                assert version==67 and req.startswith(b"CONNECT 127.0.0.1:")
                assert b"Proxy-Authorization: Basic "+base64.b64encode(("test:"+secret).encode()) in req
                port=int(req.split()[1].split(b":")[1])
                name="CONNECT"
                reply=b"HTTP/1.1 200 OK\r\n\r\n"
            assert port in (target,jump)
            log.append((name,port))
            src,remote=await asyncio.open_connection("127.0.0.1",port)
            w.write(reply)
            async def pump(a,b):
                try:
                    while block:=await a.read(8192):
                        b.write(block)
                        await b.drain()
                finally:
                    b.close()
            await asyncio.gather(pump(r,remote),pump(src,w))
        except (OSError,asyncio.IncompleteReadError):
            pass
        except Exception as exc:
            failures.append(type(exc).__name__)
        finally:
            if remote: remote.close()
            w.close()
            active.discard(w)
    down=await asyncio.start_server(proxy,"127.0.0.1",0)
    downport=down.sockets[0].getsockname()[1]
    async with await asyncio.start_server(proxy,"127.0.0.1",0) as service:
        down.close()
        await down.wait_closed()
        env.update(WINSCP_UITEST="terminal-test|routes",TEST_PROXY_SECRET=secret,
                   TEST_PROXY_PORT=str(service.sockets[0].getsockname()[1]),TEST_DOWN=str(downport))
        proc=await asyncio.create_subprocess_exec(sys.argv[1],env=env,stdout=-1,stderr=-2)
        sockets=set()
        async def sample():
            while proc.returncode is None:
                pairs=[list(map(int,row.split())) for row in subprocess.check_output(["ps","-ax","-o","pid=,ppid="]).splitlines()]
                ids={proc.pid}
                for _ in range(4):
                    ids.update(pid for pid,parent in pairs if parent in ids)
                listing=subprocess.run(["ps","-ww","-p",",".join(map(str,ids)),"-o","command="],capture_output=True).stdout
                for line in listing.splitlines():
                    if b"freescp-" in line and (b"/usr/bin/ssh" in line or b"/usr/bin/nc" in line):
                        assert secret.encode() not in line and env["SYNC_PASSWORD"].encode() not in line
                        sockets.update(re.findall(rb"/tmp/freescp-[A-Za-z0-9]+/socket",line))
                await asyncio.sleep(.2)
        monitor=asyncio.create_task(sample())
        try:
            out,_=await asyncio.wait_for(proc.communicate(),45)
        finally:
            if proc.returncode is None:
                proc.kill()
                await proc.wait()
            await monitor
        assert secret.encode() not in out and env["SYNC_PASSWORD"].encode() not in out
        print(log,events,flush=True)
        assert proc.returncode==0 and b"PASS proxy routes" in out,out[-600:]
        for _ in range(30):
            if not active: break
            await asyncio.sleep(.1)
        assert not failures and not active and sockets
        assert not any(Path(p.decode()).exists() for p in sockets)
        assert log[:5]==[("SOCKS4",target),("SOCKS5",target),("CONNECT",target),("SOCKS5",jump),("denied",0)]
        assert log[-1]==("SOCKS5",target) and events.count("shell")==5 and events.count("jump")==1
        print("PASS terminal routes, exclusions, jump, refusal, key change, tabs, secret checks and cleanup")

with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve(),check))
