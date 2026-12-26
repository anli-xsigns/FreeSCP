"""Qt history tests in an isolated persistent profile across two launches."""
from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp).resolve()
    (root / ".sync-test").touch()
    (root / "out").mkdir()
    (root / "tree").mkdir()
    for name in ["a", "tree/file.txt", "tree/no.bin", "cancel", "skip.bin"]:
        (root / name).write_bytes(b"123456789")
    for phase in ["create", "restart"]:
        env = dict(PATH="/usr/bin:/bin", QT_QPA_PLATFORM="offscreen", HOME=str(root),
                   CFFIXED_USER_HOME=str(root), SYNC_ROOT=str(root), FREESCP_KEYCHAIN="off",
                   WINSCP_UITEST="transfer-history-test|" + phase)
        subprocess.run([sys.argv[1]], env=env, check=True, timeout=25)
        data = (root / "state/transfer-history.ini").read_bytes()
        data += (root / "state/file-actions.ini").read_bytes()
        assert not any(secret in data for secret in [b"pw-secret", b"token=bad", b"private key=bad"])
    for name in ["a", "tree/file.txt", "cancel"]:
        assert (root / "out" / name).read_bytes() == (root / name).read_bytes()
    assert not (root / "out/skip.bin").exists()
    assert (root / "out/missing").read_bytes() == b"retry"
    print("PASS files retained and secrets excluded")
