"""Run test_sync_ui against disposable, read-only loopback FTP accounts (pyftpdlib)."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time

from pyftpdlib.authorizers import DummyAuthorizer
from pyftpdlib.handlers import FTPHandler
from pyftpdlib.ioloop import IOLoop
from pyftpdlib.servers import ThreadedFTPServer

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp).resolve()
    (root / ".sync-test").touch()
    slow = threading.Event()
    fast = threading.Event()
    overlap = threading.Event()
    attempts = []

    class Handler(FTPHandler):
        authorizer = DummyAuthorizer()

        def on_connect(self):
            attempts.append(self.remote_port)

        def ftp_USER(self, line):
            # Reject only once the connection thread has registered its socket.
            if (root / "reject").exists():
                self.respond("421 Test server unavailable")
                self.close_when_done()
                return
            super().ftp_USER(line)

        def ftp_RETR(self, file):
            time.sleep(0.6)
            return super().ftp_RETR(file)

        def ftp_PASS(self, line):
            if self.username == "Slow":
                slow.set()
                if fast.wait(6):
                    overlap.set()
                time.sleep(1)
            if self.username == "Fast":
                assert slow.wait(6)
            if self.username == "Cancel":
                time.sleep(1)
            super().ftp_PASS(line)

        def on_login(self, username):
            if username == "Fast":
                fast.set()

    servers = []
    threads = []
    stop = threading.Event()

    def serve(server):
        while not stop.is_set():
            server.serve_forever(timeout=0.05, blocking=False, handle_exit=False)

    for name in ("Slow", "Fast", "Cancel"):
        home = root / name
        (home / name).mkdir(parents=True)
        (home / name / "defer.bin").write_bytes(b"delayed")
        (home / name / "removal.bin").write_bytes(b"copy only")
        (home / name / "probe.bin").write_bytes(b"tab-transfer" * 8192)
        Handler.authorizer.add_user(name, "test-" + name, str(home), perm="elrw")
        server = ThreadedFTPServer(("127.0.0.1", 0), Handler, ioloop=IOLoop())
        servers.append(server)
        thread = threading.Thread(target=serve, args=(server,), daemon=True)
        threads.append(thread)
        thread.start()
    try:
        for mode in sys.argv[2:]:
            slow.clear()
            fast.clear()
            overlap.clear()
            env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                       QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root), FREESCP_KEYCHAIN="off",
                       WINSCP_SETTINGS_ORG="test-" + mode, WINSCP_UITEST="tab-test|" + mode,
                       TEST_PORTS=",".join(str(s.socket.getsockname()[1]) for s in servers))
            subprocess.run([sys.argv[1]], env=env, check=True, timeout=65)
            assert overlap.is_set()
            if mode == "startup":
                env.pop("WINSCP_UITEST")
                for phase, count in (("seed", 2), ("protected", 0), ("protected", 0), ("restore", 1),
                                     ("empty", 0), ("broken", 0), ("partial", 2), ("cancel", 1), ("disabled", 0)):
                    if phase == "protected":
                        if "WINSCP_NO_AUTOLOGIN" in env:
                            env.pop("WINSCP_NO_AUTOLOGIN")
                            env["WINSCP_UITEST"] = "quit"
                        else:
                            env["WINSCP_NO_AUTOLOGIN"] = "1"
                    else:
                        env.pop("WINSCP_UITEST", None)
                    attempts.clear()
                    subprocess.run([sys.argv[1]], env=dict(env, TEST_STARTUP=phase), check=True, timeout=25)
                    assert len(attempts) == count, (phase, len(attempts), count)
            if mode == "workspace":
                env["WINSCP_UITEST"] = "tab-test|workspace-restart"
                subprocess.run([sys.argv[1]], env=env, check=True, timeout=65)
            print("PASS", mode, "concurrent server logins")
    finally:
        stop.set()
        for thread in threads:
            thread.join()
        for server in servers:
            server.close_all()
