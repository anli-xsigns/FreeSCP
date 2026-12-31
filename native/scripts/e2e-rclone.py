#!/usr/bin/env python3
"""Test the pinned rclone binary against an isolated loopback WebDAV server."""
import http.server, importlib.util, os, re, shutil, signal, socket, stat, subprocess, sys, tempfile, threading, time

HERE = os.path.dirname(os.path.abspath(__file__))


def get_rclone():
    spec = importlib.util.spec_from_file_location("get_rclone", os.path.join(HERE, "get-rclone.py")); m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
    return os.environ.get("RCLONE") or m.get()


BUILD = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else sys.exit(__doc__)
CLI = os.path.join(BUILD, "ui-qt", "freescp-bridge-cli")
R = get_rclone()
D = os.path.realpath(tempfile.mkdtemp(prefix="fsrc-e2e-"))
PLAIN = b"\xe2\x80\x9b"
lock, passed, failed = threading.Lock(), [0], [0]
servers = []


def free_port():
    s = socket.socket(); s.bind(("127.0.0.1", 0)); p = s.getsockname()[1]; s.close(); return p


def rclone(*a):
    return subprocess.run([R, *a], env=ENV, capture_output=True, text=True, check=True).stdout.strip()


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f: f.write(data)


def read(path):
    try:
        with open(path, "rb") as f: return f.read()
    except OSError: return None


def tree(root):
    r = {}
    for d, ds, fs in os.walk(root, followlinks=True):
        for n in ds: r[os.path.relpath(os.path.join(d, n), root)] = None
        for n in fs: r[os.path.relpath(os.path.join(d, n), root)] = read(os.path.join(d, n))
    return r


class Case:
    def __init__(self, name): self.name = name; self.t = time.time(); self.dir = os.path.join(D, "l", name); os.makedirs(self.dir, exist_ok=True)

    def check(self, what, good, out=""):
        with lock:
            (passed if good else failed)[0] += 1
            now = time.time(); print("  %s %s: %s  (%.1f s)" % ("ok   " if good else "FAIL ", self.name, what, now - self.t), flush=True); self.t = now
            if not good and out: print("\n".join("        | " + l[:220] for l in out.splitlines()[-14:]), flush=True)

    def run(self, *commands, options=(), host=None, env=None, timeout=60, meanwhile=None):
        e = dict(ENV, FREESCP_LOG_DIR=os.path.join(self.dir, "log"), WINSCP_INI=os.path.join(self.dir, "engine.ini"), **(env or {}))
        p = subprocess.Popen([CLI, "proto=rclone", "host=" + (host or self.name), *options, "--", *commands], env=e, stdin=subprocess.DEVNULL,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
        if meanwhile: meanwhile(p)
        try: out = p.communicate(timeout=timeout)[0]
        except subprocess.TimeoutExpired: p.kill(); out = p.communicate()[0] + "\nTIMEOUT"
        self.code = p.returncode
        return out


def storage(name, base, real):
    """`base`: where to work in it; `real`: the same directory on this computer, None if it is not readable there"""
    c = Case(name); L = c.dir
    B = ("/" + base).rstrip("/")
    big = os.urandom(3000000); write(L + "/big.bin", big); os.utime(L + "/big.bin", (1577934245, 1577934245))
    strange = ["ö ü 'q\" #%&?.txt", "a\uff0fb\u201bc", "-dash", " space ", "\u201b", "line\nbreak", "%41", "a:b"]      # (not "\\": the engine refuses to download such names, with every protocol)
    if name in ("s3", "dav", "davwrap"): strange.remove(" space ")
    if name not in ("plain", "crypt"): strange.remove("line\nbreak")      # (these servers of rclone do not keep them)
    for n in strange: write(L + "/tree/a/b/" + n, n.encode())
    write(L + "/tree/null", b""); write(L + "/tree/noext", b"x"); os.symlink("a/b", L + "/tree/link")
    os.makedirs(L + "/down"); os.makedirs(L + "/tree/empty")

    out = c.run("mkdir|%s/new" % B, "ls|%s/new" % B, "put|%s/big.bin|%s/new/" % (L, B), "ls|%s/new" % B, "get|%s/new/big.bin|%s/down/" % (B, L))
    c.check("a new directory, a file up and down", c.code == 0 and read(L + "/down/big.bin") == big and "3000000 big.bin" in out, out)
    if name not in ("dav", "davwrap"):
        c.check("... with its time, in the listing and here", "[Jan  2 " in out and int(os.stat(L + "/down/big.bin").st_mtime) == 1577934245, out)
    out = c.run("put|%s/tree|%s/" % (L, B), "ls|%s/tree/a/b" % B, "get|%s/tree|%s/down/" % (B, L))
    t, g = tree(L + "/tree"), tree(L + "/down/tree")
    diff = sorted(repr(k) for k in set(t) | set(g) if t.get(k, 0) != g.get(k, 0))
    c.check("a directory tree with strange names, up and down", c.code == 0 and t == g, "\n".join(l for l in out.splitlines() if "FAIL" in l) + "\n" + "\n".join(diff))

    write(L + "/one", b"one"); write(L + "/sub/one", b"other")
    out = c.run("put|%s/one|%s/" % (L, B), "ls|%s" % B, "rename|one|two", "ls|%s" % B, "dup|two|%s/new" % B, "mv|two|%s/new|three" % B, "ls|%s/new" % B)
    c.check("rename, duplicate, move", c.code == 0 and " two " in out.split("mv|")[-1] and " three " in out.split("mv|")[-1] and re.search(r"OK +rename[\s\S]* two ", out) is not None, out)
    out = c.run("ls|%s" % B, "rename|tree|Tree 2", "ls|%s" % B, "ls|%s/Tree 2/a/b" % B, "rename|%s|x" % strange[0], "ls|%s/" % B, "mv|Tree 2|%s/new" % B, "ls|%s/new/Tree 2/a/b" % B)
    c.check("a directory renamed and moved", c.code == 0 and out.count(strange[1]) == 2 and "Tree 2" in out, out)
    out = c.run("ls|%s/new" % B, "rename|three|two", "ls|%s/new" % B, env={"WINSCP_QUERY_ANSWER": "No"})
    c.check("renaming onto another file asks; No: both stay", "CONFIRM" in out and " two " in out and " three " in out.split("rename|")[-1], out)
    out = c.run("ls|%s/new/Tree 2" % B, "mv|a|%s/new/Tree 2/a" % B, "ls|%s/new/Tree 2/a/b" % B)
    c.check("a directory is not moved into itself", c.code != 0 and strange[1] in out, out)

    # overwriting, and giving up in the middle of it
    write(L + "/keep.bin", b"the old one"); slow = os.urandom(6000000); os.makedirs(L + "/v2", exist_ok=True); write(L + "/v2/keep.bin", slow)
    out = c.run("put|%s/keep.bin|%s/" % (L, B), "set|speed=1000", "cancelafter|600000", "put|%s/v2/keep.bin|%s/" % (L, B), "cancelafter|0", "ls|%s" % B, "get|%s/keep.bin|%s/down/" % (B, L))
    c.check("an upload over a file, cancelled in the middle: the old one stays whole", read(L + "/down/keep.bin") == b"the old one" and " 11 keep.bin" in out, out)
    c.check("... and nothing of the half is left", "partial" not in out and "filepart" not in out, out)
    t0 = time.time(); out = c.run("put|%s/v2/keep.bin|%s/" % (L, B), "ls|%s" % B)
    c.check("the same upload to its end", c.code == 0 and "6000000 keep.bin" in out and "filepart" not in out, out)
    write(L + "/down/keep.bin", b"mine"); os.chmod(L + "/down/keep.bin", 0o640)
    out = c.run("set|speed=1000", "cancelafter|600000", "get|%s/keep.bin|%s/down/" % (B, L))
    c.check("a download over a file, cancelled: the old one stays, no half is left", read(L + "/down/keep.bin") == b"mine" and not [n for n in os.listdir(L + "/down") if "part" in n], out)
    out = c.run("get|%s/keep.bin|%s/down/" % (B, L))
    c.check("a download over a file: the new contents, the old rights", read(L + "/down/keep.bin") == slow and stat.S_IMODE(os.stat(L + "/down/keep.bin").st_mode) == 0o640, out)

    # Stop only the child daemon of this disposable bridge.
    write(L + "/move.bin", slow)
    marker=L+"/helper.pid"
    wrapper=L+"/helper"
    write(wrapper,b'#!/bin/sh\ntest ! -e "$TEST_PID" || exit 1\necho $$ > "$TEST_PID"\nexec "$TEST_RCLONE" "$@"\n')
    os.chmod(wrapper,0o700)
    stopped=[]
    def kill(p):
        for i in range(100):
            if os.path.isfile(marker): break
            time.sleep(.05)
        time.sleep(1.5)
        if p.poll() is None and os.path.isfile(marker):
            pid=int(read(marker))
            os.kill(pid,signal.SIGKILL)
            stopped.append(pid)
    out=c.run("set|speed=800","put|%s/move.bin|%s/" % (L,B),meanwhile=kill,options=["reopen=1"],
              env=dict(TEST_PID=marker,TEST_RCLONE=R,FREESCP_RCLONE=wrapper))
    c.check("interrupted upload reports failure and retains source",
            stopped and c.code>0 and "TIMEOUT" not in out and read(L+"/move.bin")==slow,out)
    out=c.run("put|%s/move.bin|%s/" % (L,B),"ls|%s" % B,"rename|move.bin|Move.bin",
              "ls|%s" % B,"get|%s/Move.bin|%s/down/" % (B,L))
    c.check("case-only rename retains bytes",c.code==0 and read(L+"/down/Move.bin")==slow,out)
    out=c.run("ls|%s" % B,"rm|Move.bin")
    c.check("remove renamed file",c.code==0,out)
    for i in range(12): write(L+"/many/%d/f%d"%(i,i),(b"%d"%i)*50000)
    out=c.run("put|%s/many|%s/"%(L,B),"get|%s/many|%s/down/"%(B,L))
    c.check("twelve sibling directories",c.code==0 and tree(L+"/many")==tree(L+"/down/many"),out)

    write(L + "/s/a", b"1"); write(L + "/s/d/b", b"22"); os.makedirs(L + "/s2", exist_ok=True)
    out = c.run("mkdir|%s/s" % B, "sync|%s/s|%s/s|up" % (L, B), "sync|%s/s|%s/s|up|dry" % (L, B), "sync|%s/s2|%s/s|down" % (L, B))
    second = out.split("SYNC ")[2] if out.count("SYNC ") > 2 else "?"
    c.check("synchronize up, then nothing is left to do, then down", c.code == 0 and tree(L + "/s") == tree(L + "/s2") and (second.startswith("0 ") or name in ("dav", "davwrap")), out)

    out = c.run("ls|%s" % B, "rm|new", "rm|many", "rm|s", "rm|keep.bin", "ls|%s" % B, "ls|%s/new" % B)
    c.check("deleting files and directories", c.code != 0 and out.count("OK   rm") == 4 and "does not exist" in out and out.split("LS ")[-1].count("\n  ") <= 2, out)
    out = c.run("ls|%s" % B, "rm|..", "ls|%s/../../.." % B)
    c.check("the way up is not deleted", "FAIL rm" in out, out)


def serve(kind, *a):
    p = port
    servers.append(subprocess.Popen([R, "serve", kind, *a, "--addr", "127.0.0.1:%d" % p], env=ENV, stdout=subprocess.DEVNULL, stderr=open(D + "/serve-" + kind + ".log", "w")))
    for _ in range(200):
        try: socket.create_connection(("127.0.0.1", p), 1).close(); return p
        except OSError: time.sleep(0.02)
    sys.exit("rclone serve %s does not start" % kind)


ENV = {k: v for k, v in os.environ.items() if not k.startswith(("RCLONE", "SSH_AUTH", "FREESCP"))}
ENV.update(HOME=D + "/home", RCLONE_CONFIG=D + "/rclone.conf", TMPDIR=D + "/tmp", FREESCP_RCLONE=R)
for n in ("home","tmp","dav"): os.makedirs(D+"/"+n)
try:
    port=free_port()
    write(D+"/rclone.conf",f"[dav]\ntype = webdav\nurl = http://127.0.0.1:{port}\nvendor = other\n".encode())
    serve("webdav",D+"/dav")
    sys.path.insert(0,os.path.join(HERE,"../ui-qt/tests"))
    import rcloneui
    rcloneui.run(BUILD,D,ENV)
    if "ui" in sys.argv[2:]: sys.exit(0)
    storage("dav","",None)
finally:
    for server in servers:
        server.terminate()
        server.wait(timeout=10)
    shutil.rmtree(D,ignore_errors=True)
print("passed %d, failed %d" % (passed[0],failed[0]))
sys.exit(1 if failed[0] or not passed[0] else 0)
