"""Isolated template lifecycle, with a process restart and real file operations."""
from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp).resolve()
    (root / ".sync-test").touch()
    out = root / "out"
    out.mkdir()
    for name in ("one.txt", "one.bin", "two.txt", "two.bin"):
        (root / name).write_bytes(name.encode())
    for phase in ("create", "apply"):
        env = dict(PATH="/usr/bin:/bin", QT_QPA_PLATFORM="offscreen", HOME=str(root),
                   CFFIXED_USER_HOME=str(root), SYNC_ROOT=str(root), FREESCP_KEYCHAIN="off",
                   WINSCP_UITEST="preset-test|" + phase)
        subprocess.run([sys.argv[1]], env=env, check=True, timeout=20)
    assert sorted(p.name for p in out.iterdir()) == ["one.txt", "two.bin"]
    assert (out / "one.txt").read_bytes() == (root / "one.txt").read_bytes()
    assert (out / "two.bin").read_bytes() == b"two.bin" and not (root / "two.bin").exists()
    assert (root / "two.txt").read_bytes() == b"two.txt"
    print("PASS independent masks, byte comparison and filtered move")
