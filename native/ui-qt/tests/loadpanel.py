"""Opt-in offscreen benchmark. Three warm-up passes followed by ten repetitions."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

# Include the cold measurements. macOS caches large freed allocations over
# several passes. Use a fixed warm-up, never a window selected after the run.
warmup=3
cycles=1 if "--baseline" in sys.argv else warmup+10
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp).resolve()
    (root/".sync-test").touch()
    env=dict(PATH=os.environ["PATH"],HOME=str(root),CFFIXED_USER_HOME=str(root),
             XDG_CONFIG_HOME=str(root),SYNC_ROOT=str(root),QT_QPA_PLATFORM="offscreen",
             FREESCP_KEYCHAIN="off",FREESCP_LOG_DIR=str(root),
             WINSCP_UITEST=f"load-test|{cycles}")
    idle=[]
    with subprocess.Popen([sys.argv[1]],env=env,stderr=subprocess.PIPE,text=True) as p:
        for line in p.stderr:
            if line.startswith("IDLE "):
                if sys.platform=="darwin":
                    rss=int(subprocess.check_output(["ps","-o","rss=","-p",str(p.pid)]))
                else:
                    rss=int(Path(f"/proc/{p.pid}/status").read_text().split("VmRSS:")[1].split()[0])
                idle.append(rss)
                print(line.strip(),"rss_KiB",rss,flush=True)
            elif not line.startswith("This plugin"):
                print(line.strip(),flush=True)
        assert p.wait()==0 and len(idle)==cycles
    if cycles>1:
        print("RSS cold / warmed / final (KiB)",idle[0],idle[warmup-1],idle[-1])
        assert idle[-1]<=idle[warmup-1]*1.10,idle
