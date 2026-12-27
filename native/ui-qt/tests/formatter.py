"""Exercise editor input in a private offscreen profile."""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

with tempfile.TemporaryDirectory() as home:
    root = Path(home).resolve()
    (root / ".sync-test").touch()
    env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
               SYNC_ROOT=str(root), FREESCP_KEYCHAIN="off", WINSCP_UITEST="formatter-test",
               QT_QPA_PLATFORM="offscreen", DASH_SHOT=os.getenv("DASH_SHOT", ""))
    program = root / "program $ ; test"
    program.write_text("""#!/bin/sh
test "$2" = 'two words; $x' || exit 3
pwd > "$(dirname "$0")/marker"
case "$1" in
upper) tr a-z A-Z ;;
fail) exit 2 ;;
invalid) printf '\\377' ;;
slow|cancel) exec sleep 3 ;;
edit) sleep 0.2; cat ;;
esac
""")
    program.chmod(0o700)
    subprocess.run([sys.argv[1]], env=env, check=True, timeout=30)
    assert not Path((root / "marker").read_text().strip()).exists()
