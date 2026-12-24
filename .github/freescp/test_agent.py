from argparse import Namespace
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch, Mock

import agent
import controller as ctl


class AgentTests(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def test_sole_writer(self):
        owner = dict(id=8227996, permissions=dict(push=True))
        other = dict(id=42, permissions=dict(push=True))
        with patch.object(ctl, "call", side_effect=[[owner], [owner, other], [], [owner]*100]):
            self.assertEqual([agent.sole_writer("token") for _ in range(4)], [True, False, False, False])

    def test_policy(self):
        ordinary = ["docs/a.md", "native/ui-qt/editor.cpp", "native/rtlcompat/src/File.cpp"]
        self.assertTrue(agent.allowed(ordinary, True, "vm", False))
        self.assertTrue(agent.allowed(ordinary, False, "hosted", False))
        self.assertFalse(agent.allowed(ordinary, False, "vm", True))
        for path in [".github/workflows/pr.yml", "native/scripts/build-linux.sh",
                     "native/ui-qt/tests/logic_test.cpp", "native/ui-qt/CMakeLists.txt",
                     "native/ui-qt/../scripts/helper.cpp", ".gitattributes", "unclassified"]:
            self.assertFalse(agent.allowed(ordinary + [path], True, "vm", False))
            self.assertTrue(agent.allowed([path], True, "vm", True))
            self.assertFalse(agent.allowed([path], False, "hosted", True))
        self.assertFalse(agent.allowed([], True, "vm", False))

    def test_budget_survives_restart(self):
        times = [0, 30, 60, 120, 180, 500]
        self.assertEqual([agent.reserve(self.root / "attempts", t) for t in times],
                         [True, False, True, False, True, False])

    def test_recover_only_owned(self):
        folder = self.root / "check-45/build"
        folder.mkdir(parents=True)
        name = "fsc-123456abcdef"
        (folder / "vm-name").write_text(name)
        with patch("agent.subprocess.run") as run:
            agent.recover(self.root)
            run.assert_not_called()
            (folder.parent / "automatic").touch()
            run.side_effect = [Mock(stdout=name), Mock(), Mock(), Mock(stdout="")]
            agent.recover(self.root)
            self.assertEqual(run.call_args_list[2].args[0][1:], ["delete", name])
            agent.recover(self.root)
            self.assertEqual(run.call_count, 4)

    def test_current_evidence_only(self):
        c = dict(app={"id": agent.APP_ID}, id=1, name=agent.NAME, head_sha="h",
                 external_id="current:" + "f"*64, status="completed", conclusion="success")
        self.assertTrue(agent.ready([c], "h", "current"))
        self.assertFalse(agent.ready([c], "h", "old"))
        self.assertFalse(agent.ready([c, dict(c, id=2, conclusion="failure")], "h", "current"))

    def test_approval_pins_all_revisions(self):
        args = Namespace(pr=1, base="b", head="h", vm=self.root)
        with patch.object(agent, "STATE", self.root), patch.object(ctl, "run") as run, \
                patch.object(ctl, "call", return_value={"check_runs": []}):
            agent.process("token", args)
            authorize = run.call_args.args[1]
            (self.root / "approve-1-b-h").write_text("pr:1:b:m:linux")
            self.assertFalse(authorize("pr:1:b:x:linux", "linux", [], True))
            self.assertTrue(authorize("pr:1:b:m:linux", "linux", [], True))
            args.head = "new"
            self.assertFalse(authorize("pr:1:b:m:linux", "linux", [], True))

    def test_changed_head_never_reports_success(self):
        head, base, merge = "a"*40, "b"*40, "c"*40
        args = Namespace(pr=1, head=head, base=base, vm=self.root, driver=self.root)
        pr = dict(number=1, draft=False, state="open", user={"id": 8227996},
                  base=dict(ref="main", repo={"id": ctl.FORK_ID}, sha=base),
                  head=dict(repo={"id": ctl.FORK_ID}, sha=head), mergeable=True,
                  merge_commit_sha=merge)
        ref = dict(object=dict(sha=base))
        with patch.object(ctl, "git", side_effect=["https://github.com/" + ctl.REPO + ".git",
                         "", "", merge, base + " " + head, ":100644 100644 a b M\0native/ui-qt/a.cpp\0"]), \
                patch.object(ctl, "package", return_value="d"*64), \
                patch.object(ctl, "call", side_effect=[ref, pr, {"id": 10}, ref,
                             dict(pr, head=dict(sha="d"*40)), {}]) as call:
            with self.assertRaisesRegex(ValueError, "stale"):
                ctl.run(args, lambda *a: True, "token")
            self.assertEqual(call.call_args.args[3]["conclusion"], "failure")
