import itertools
from controller import check_tests
from pathlib import Path
import subprocess
import textwrap
import unittest

from controller import FORK_ID, target
from proof import APP_ID, NAME, verify


class Checks(unittest.TestCase):
    def test_required_native_tests(self):
        names = ("rtlcompat format wintime syscerts uilogic localplanner syncplanner "
                 "synchistory localsync prefixcomparison verificationstream scpretry "
                 "syncbaseline syncrecovery syncdialogmodel syncpreviewmodel syncoptions syncsession")
        log = "".join(f"Test #{i}: {name} ...... Passed 0.01 sec\n" for i, name in enumerate(names.split()))
        log += ("100% tests passed out of 18\nPASS x86_64 rtlcompat/test_rtlcompat\n"
                "PASS x86_64 rtlcompat/test_format\nPASS x86_64 rtlcompat/test_wintime\n"
                "PASS x86_64 ui-qt/test_uilogic\nPASS arm64 launch and harness\nPASS x86_64 launch and harness\n")
        check_tests(log)
        for missing in ("syncplanner", "wintime", "100%", "PASS x86_64 ui-qt", "PASS arm64"):
            with self.assertRaises(ValueError):
                check_tests(log.replace(missing, "missing"))

    def test_evidence(self):
        good = dict(app={"id": APP_ID}, name=NAME, head_sha="a"*40, status="completed",
                    conclusion="success", external_id="pr:1:base:merge:vm:" + "f"*64)
        def check(**changes):
            return verify(dict(good, **changes), APP_ID, NAME, "a"*40, "pr:1:base:merge:vm")
        self.assertEqual(check(), "f"*64)
        for change in [dict(app={"id": 15368}), dict(name="other"), dict(head_sha="b"*40),
                       dict(status="in_progress"), dict(conclusion="failure"), dict(conclusion="skipped"),
                       dict(conclusion="neutral"), dict(external_id="pr:1:base:old:vm:" + "f"*64),
                       dict(external_id="pr:1:base:merge:vm:fake")]:
            with self.assertRaises(ValueError):
                check(**change)

    def test_target(self):
        repo = {"id": FORK_ID}
        pr = dict(state="open", number=1, user={"id": 8227996}, head=dict(repo=repo, sha="head"),
                  base=dict(repo=repo, ref="main", sha="base"), mergeable=True, merge_commit_sha="c"*40)
        self.assertTrue(target(pr, 1, "head", "base")[1])
        for args in [(1, "old", "base"), (1, "head", "old"), (2, "head", "base")]:
            with self.assertRaises(ValueError):
                target(pr, *args)
        pr["head"]["repo"] = {"id": 111}
        self.assertFalse(target(pr, 1, "head", "base")[1])

    def test_required_gate(self):
        workflow = Path(__file__).resolve().parents[1] / "workflows/pr.yml"
        shell = textwrap.dedent(workflow.read_text().rsplit("run: |", 1)[1])
        states = ["success", "skipped", "failure", "cancelled"]
        for local, linux, mac in itertools.product([True, False], repeat=3):
            for l, h, v in itertools.product(states, repeat=3):
                want = (l == ("success" if linux else "skipped")
                        and h == ("success" if mac and not local else "skipped")
                        and v == ("success" if mac and local else "skipped"))
                env = dict(SCOPE="success", LOCAL=str(local).lower(), LINUX=f"{linux}:{l}".lower(),
                           MAC=f"{mac}:{h}:{v}".lower())
                def passes():
                    return subprocess.run(["bash", "-ec", shell], env=env).returncode == 0
                self.assertEqual(passes(), want, env)
                if want:
                    env["SCOPE"] = "failure"
                    self.assertFalse(passes())


if __name__ == "__main__":
    unittest.main()
