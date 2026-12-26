"""Run from an empty profile against the installed binary. Read only embedded data."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

exe=Path(sys.argv[1]).resolve()
required={"home","login","transfer","queue","sync","storage","terminal","backup","automation","updates"}
for language,title in (("de","Benutzerhandbuch"),("en","User guide")):
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp).resolve()
        (root/".sync-test").touch()
        env=dict(PATH=os.environ["PATH"],HOME=str(root),CFFIXED_USER_HOME=str(root),
                 XDG_CONFIG_HOME=str(root),XDG_DATA_HOME=str(root),SYNC_ROOT=str(root),
                 WINSCP_SETTINGS_ORG="GuideFixture",QT_QPA_PLATFORM="offscreen",
                 FREESCP_KEYCHAIN="off",FREESCP_LANGUAGE=language,FREESCP_LOG_DIR=str(root))
        # macdeployqt normally ships only the Cocoa platform. The package
        # check can supply the matching Qt offscreen test plugin externally.
        if "QT_QPA_PLATFORM_PLUGIN_PATH" in os.environ:
            env["QT_QPA_PLATFORM_PLUGIN_PATH"]=os.environ["QT_QPA_PLATFORM_PLUGIN_PATH"]
        def run(*args,**extra):
            p=subprocess.run([exe,*args],env=dict(env,**extra),cwd=root,timeout=25,
                             text=True,capture_output=True)
            assert p.returncode==0,(p.returncode,p.stderr[-400:])
            return p.stdout+p.stderr
        output=run(WINSCP_UITEST="guide-check")
        assert "PASS guide" in output and "TITLE "+title in output,output[-600:]
        rows=json.loads(next(line[6:] for line in output.splitlines() if line.startswith("GUIDE ")))
        chapters={row["id"]:row for row in rows}
        assert required<=chapters.keys() and len(chapters)==len(rows)
        assert set(chapters["home"]["links"])>=required-{"home"}
        examples=set()
        for key,row in chapters.items():
            assert all(row[language]) and len(row[language])>=3
            assert all(link in chapters for link in row["links"])
            examples.update(row.get("examples",[]))
        for key in ("home","login","queue","transfer","sync","automation"):
            assert "TOPIC "+key+" "+chapters[key][language][0] in output,key
        assert {"--help","--version"}<=examples
        usage=run("--help")
        for option in examples:
            assert option in ("--help","--version") and option in usage
            assert "FreeSCP" in run(option)
        print("PASS",language,len(rows),"chapters, links, search, history, F1, contexts, CLI")
