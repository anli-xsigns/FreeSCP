import os,sys,socket,time,secrets,subprocess,tempfile,contextlib
from pathlib import Path
@contextlib.contextmanager
def boot(with_docker=False):
    name="freescp-guest-"+secrets.token_hex(6)
    token=secrets.token_hex(20)
    with tempfile.TemporaryFile() as stream:
        p=subprocess.Popen(["docker","run","-i","--rm","--name",name,"--cpus","2","--memory","2900m" if with_docker else "1800m","-p","127.0.0.1::2222","freescp-docker-guest:240" if with_docker else "freescp-system-guest:238"],stdin=subprocess.PIPE,stdout=stream,stderr=stream)
        try:
            p.stdin.write((token+"\n").encode())
            p.stdin.flush()
            time.sleep(2)
            port=int(subprocess.check_output(["docker","port",name,"2222/tcp"]).decode().split(":")[-1])
            for _ in range(80 if with_docker else 45):
                if p.poll()!=None: break
                try:
                    with socket.create_connection(("127.0.0.1",port),1) as conn:
                        conn.settimeout(1)
                        if conn.recv(100).startswith(b"SSH-"):
                            print("Guest SSH ready",flush=True)
                            break
                except OSError:pass
                time.sleep(.6)
            else:
                stream.seek(0)
                raise RuntimeError("boot failed: "+stream.read()[-700:].decode(errors="replace"))
            if p.poll()!=None: raise RuntimeError("guest exited")
            yield port,token
        finally:
            if p.poll()==None:
                subprocess.run(["docker","stop","-t","1",name],stdout=subprocess.DEVNULL)
            p.wait(timeout=10)
if __name__=="__main__":
    with boot() as server:
        print("PASS guest startup")
