"""Check running bundles and the private Qt offscreen clipboard."""
import os
from pathlib import Path
import plistlib
import subprocess
import sys
import tempfile

builds=set()
for path in sys.argv[1:]:
    contents=Path(path).resolve()/"Contents"
    with (contents/"Info.plist").open("rb") as f:
        meta=plistlib.load(f)
    build=meta["CFBundleVersion"]
    revision=meta["FreeSCPSourceRevision"]
    assert build.isdigit() and meta["CFBundleShortVersionString"]=="1.0.0"
    assert meta["CFBundleIdentifier"]=="org.freescp.app"
    assert build not in builds
    builds.add(build)
    for locale in ("de_DE","en_US"):
        with tempfile.TemporaryDirectory() as home:
            env=dict(PATH="/usr/bin:/bin",HOME=home,CFFIXED_USER_HOME=home,FREESCP_KEYCHAIN="off",
                     QT_QPA_PLATFORM="offscreen",WINSCP_UITEST="about-test",FREESCP_LANGUAGE=locale)
            result=subprocess.run([contents/"MacOS"/meta["CFBundleExecutable"]],env=env,
                capture_output=True,text=True,timeout=20,check=True)
            text=result.stderr
            assert "<h2>FreeSCP</h2>" in text and "https://github.com/anli-xsigns/FreeSCP" in text,text[-800:]
            for word in ("Oriol Egea","Martin Přikryl","GPLv3","WinSCP","anli-xsigns"):
                assert word in text
            assert ("Mitwirkende und Lizenz" if locale=="de_DE" else "Contributors and license") in text
            lines=text.split("COPY ",1)[1].splitlines()[:8]
            assert lines[:5]==["FreeSCP","Fork: anli-xsigns/FreeSCP","Version: 1.0.0","Build: "+build,
                "Commit: "+(revision or ("Unbekannt" if locale=="de_DE" else "Unknown"))],lines
            assert len(lines)==8 and lines[5].endswith("0.7.0") and not any("/" in line for line in lines[2:])
            print("PASS",locale,build,revision)
