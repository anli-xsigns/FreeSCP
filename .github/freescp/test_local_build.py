import io
from pathlib import Path
import tarfile
import tempfile
import unittest
from unittest.mock import patch

import local_build as lb


class LocalBuildTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()

    def test_checkout(self):
        code = self.root
        def git(*args):
            return lb.git(code, *args)
        git("init", "-q", "-b", "main")
        git("config", "user.name", "Local tests")
        git("config", "user.email", "local@example.invalid")
        git("remote", "add", "origin", lb.ORIGIN)
        (code / ".gitignore").write_text("build/\n")
        (code / "file").write_text("original")
        git("add", ".")
        git("commit", "-qm", "original")
        old = lb.clean(code)
        git("switch", "-qc", "candidate")
        (code / "file").write_text("new")
        git("commit", "-qam", "new")
        new = git("rev-parse", "HEAD")
        with self.assertRaises(ValueError):
            lb.advance(code, new)
        git("switch", "-q", "main")
        (code / "build").mkdir()
        (code / "build/keep").write_text("private")
        (code / "untracked").touch()
        with self.assertRaises(ValueError):
            lb.advance(code, new)
        (code / "untracked").unlink()
        (code / "file").write_text("unsaved")
        with self.assertRaises(ValueError):
            lb.advance(code, new)
        git("add", "file")
        with self.assertRaises(ValueError):
            lb.advance(code, new)
        self.assertEqual((code / "file").read_text(), "unsaved")
        (code / "file").write_text("original")
        git("add", "file")
        lb.advance(code, new)
        self.assertEqual(lb.clean(code), new)
        self.assertEqual((code / "build/keep").read_text(), "private")
        with self.assertRaises(RuntimeError):
            lb.advance(code, old)
        git("remote", "remove", "origin")
        with self.assertRaises(RuntimeError):
            lb.clean(code)

    def test_evidence(self):
        pr = dict(number=3, merged_at="now", merge_commit_sha="main", head=dict(sha="h"),
                  base=dict(ref="main", repo={"id": lb.ctl.FORK_ID}, sha="parent"))
        merge = "c"*40
        test = dict(sha=merge, parents=[dict(sha="parent"), dict(sha="h")], tree=dict(sha="tree"))
        gate = dict(app=dict(id=15368), name="FreeSCP required", id=12, head_sha="h",
                    conclusion="success", status="completed")
        proof = dict(gate, app=dict(id=lb.APP_ID), name=lb.NAME, id=14,
                     external_id=f"pr:3:parent:{merge}:vm:" + "f"*64)
        def verify(checks, obj=test):
            return lb.check_proof(pr, checks, "main", "parent", "tree", lambda _: obj)
        self.assertEqual(verify([gate, proof])["pr"], 3)
        for checks in [[gate], [proof], [gate, dict(proof, head_sha="other")],
                       [gate, dict(proof, app=dict(id=1))], [dict(gate, conclusion="failure"), proof],
                       [gate, proof, dict(proof, id=15, conclusion="failure")]]:
            with self.assertRaises(ValueError):
                verify(checks)
        for obj in [dict(test, tree=dict(sha="wrong")), dict(test, parents=[])]:
            with self.assertRaises(ValueError):
                verify([gate, proof], obj)

    def test_package_boundary(self):
        for i, (name, target) in enumerate([("../bad", ""), ("FreeSCP.app/../bad", ""),
                                             ("FreeSCP.app/Contents/Frameworks/Qt", "/tmp"),
                                             ("FreeSCP.app/Contents/Frameworks/Qt", "../../bad")]):
            tmp = self.root / str(i)
            tmp.mkdir()
            with tarfile.open(tmp / "test.tar", "w") as tar:
                info = tarfile.TarInfo(name)
                if target:
                    info.type = tarfile.SYMTYPE
                    info.linkname = target
                tar.addfile(info, io.BytesIO())
            with self.assertRaises(ValueError):
                lb.unpack(tmp / "test.tar", tmp)
            self.assertFalse((self.root / "bad").exists())

    def test_previous_survives_failure(self):
        state = self.root
        versions = state / "versions"
        app = state / "FreeSCP.app"
        old, new = "a"*40, "b"*40
        for rev in (old, new):
            (versions / rev / app.name).mkdir(parents=True)
        app.symlink_to(versions / old / app.name)
        with patch.multiple(lb, APP=app, STATE=state, VERSIONS=versions), patch.object(lb, "validate") as validate:
            validate.side_effect = ValueError("Bad signature")
            with self.assertRaises(ValueError):
                lb.publish(new, old, "certificate")
            self.assertEqual(lb.current(), old)
            validate.side_effect = None
            lb.publish(new, old, "certificate")
            self.assertEqual(lb.current(), new)
            self.assertEqual((state / "previous.app").resolve(), versions / old / app.name)
            with patch.object(lb, "git", return_value=new), patch.object(lb.ctl, "package") as package:
                lb.update(state, state, "certificate")
                package.assert_not_called()
