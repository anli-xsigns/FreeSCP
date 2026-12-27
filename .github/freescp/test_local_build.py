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

    def test_sign_share(self):
        plugin = self.root / "Contents/PlugIns/FreeSCPShare.appex"
        binary = plugin / "Contents/MacOS/FreeSCPShare"
        binary.parent.mkdir(parents=True)
        binary.touch()
        plist = plugin / "Contents/Info.plist"
        plist.write_bytes(lb.plistlib.dumps(dict(CFBundleIdentifier="org.freescp.app.share",
                                                 CFBundleExecutable=binary.name)))
        with patch.object(lb, "command", return_value="arm64 x86_64") as run, patch.object(lb, "validate"):
            lb.sign(self.root, "test")
            self.assertEqual(run.call_args_list[-2].args[-2:],
                             (lb.ROOT / "native/ui-qt/share/share.entitlements", plugin))
            self.assertEqual(run.call_args.args[-1], self.root)
            binary.rename(plugin / "other")
            binary.symlink_to(plugin / "other")
            with self.assertRaisesRegex(ValueError, "extension path"):
                lb.sign(self.root, "test")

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

    def test_merge_lookup(self):
        sha = "b" * 40
        pr = dict(number=37, state="closed", merged=True, merged_at="now", merge_commit_sha=sha)
        def run(linked, direct=None, subject="Feature (#37)"):
            def api(path):
                if path == f"/commits/{sha}/pulls":
                    return linked
                self.assertEqual(path, "/pulls/37")
                self.assertIsNotNone(direct)
                return direct
            with patch.object(lb, "git", return_value=subject):
                return lb.merged_pr(sha, api)

        self.assertEqual(run([pr]), pr)
        self.assertEqual(run([], pr), pr)
        for linked in [None, {}, [pr, pr], [dict(pr, merge_commit_sha="different")]]:
            with self.assertRaises(ValueError):
                run(linked)
        for title in ["no reference", "x (#2) (#37)", "x (#37) extra", "(#0)"]:
            with self.assertRaises(ValueError):
                run([], subject=title)
        for invalid in [dict(pr, state="open"), dict(pr, number=38), dict(pr, merged=False),
                        dict(pr, merged_at=None), dict(pr, merge_commit_sha="other")]:
            with self.assertRaises(ValueError):
                run([], invalid)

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
        self.assertEqual(verify([gate, proof])["vm_digest"], "f"*64)
        docs = dict(proof, external_id=proof["external_id"].replace(":vm:", ":docs:"))
        self.assertIsNone(verify([gate, docs])["vm_digest"])
        for checks in [[gate], [proof], [gate, dict(proof, head_sha="other")],
                       [gate, dict(proof, app=dict(id=1))], [dict(gate, conclusion="failure"), proof],
                       [gate, proof, dict(proof, id=15, conclusion="failure")]]:
            with self.assertRaises(ValueError):
                verify(checks)
        for obj in [dict(test, tree=dict(sha="wrong")), dict(test, parents=[])]:
            with self.assertRaises(ValueError):
                verify([gate, proof], obj)

    def test_reuse(self):
        run = self.root / "check-14"
        build = run / "build"
        build.mkdir(parents=True)
        (run / "independent").mkdir()
        (run / "independent/removed").touch()
        (build / "removed").touch()
        (build / "success").write_text("test")
        (build / "inputs.json").write_text('{"commit":"test"}')
        archive = build / "FreeSCP-macOS-unsigned.tar"
        archive.write_bytes(b"verified")
        digest = lb.hashlib.sha256(b"verified").hexdigest()
        (build / "SHA256SUMS").write_text(digest + "  " + archive.name)
        evidence = dict(verification=14, merge="test", vm_digest=digest)
        with patch.object(lb.ctl, "package", side_effect=AssertionError):
            for wrong in (dict(evidence, merge="other"), dict(evidence, vm_digest="a"*64)):
                with self.assertRaises(ValueError):
                    lb.package_for_main("main", self.root, wrong, self.root)
            snapshot, result, source = lb.package_for_main("main", self.root, evidence, self.root)
            archive.write_bytes(b"modified")
            self.assertEqual((snapshot.read_bytes(), result, source), (b"verified", digest, "pr"))
            with tempfile.TemporaryDirectory() as tmp, self.assertRaises(ValueError):
                lb.package_for_main("main", self.root, evidence, Path(tmp))
            archive.unlink()
            archive.symlink_to(snapshot)
            with self.assertRaises(ValueError):
                lb.package_for_main("main", self.root, evidence, self.root)
            self.assertIsNone(lb.checked_package(self.root, dict(evidence, vm_digest=None), self.root))

    def test_missing_package_rebuilds(self):
        with patch.object(lb, "STATE", self.root), patch.object(lb.shutil, "disk_usage") as space, \
             patch.object(lb.ctl, "package", return_value="rebuilt") as build:
            space.return_value.free = 50 * 1024**3
            _, digest, source = lb.package_for_main("main", self.root, dict(verification=14, vm_digest="f"*64), self.root)
            build.assert_called_once()
            self.assertEqual((digest, source), ("rebuilt", "main"))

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

    def test_docs_allowlist(self):
        row = ":100644 100644 abcd dcba M"
        self.assertTrue(lb.docs_only([row, "README.md", row, "docs/porting/ROADMAP.md"]))
        for name in ("native/README.md", "docs/test.cpp", "script", ".github/test.md"):
            self.assertFalse(lb.docs_only([row, "README.md", row, name]))
        for mode in ("120000", "100755", "160000"):
            self.assertFalse(lb.docs_only([row.replace("100644", mode), "docs/README.md"]))
        for invalid in ([], [row], [row, "README.md", row]):
            self.assertFalse(lb.docs_only(invalid))

    def test_docs_and_next_build(self):
        repo = self.root / "repo"
        repo.mkdir()
        def git(*args):
            return lb.git(repo, *args)
        git("init", "-q", "-b", "main")
        git("config", "user.name", "fixture")
        git("config", "user.email", "test@example.invalid")
        def commit(name, value):
            (repo / name).write_text(value)
            git("add", name)
            git("commit", "-qm", value)
            return git("rev-parse", "HEAD")

        app = commit("app.cpp", "v1")
        doc = commit("README.md", "first")
        again = commit("README.md", "second")
        code = commit("app.cpp", "v2")
        checkout = self.root / "Code"
        git("clone", "-q", str(repo), str(checkout))
        lb.git(checkout, "switch", "-C", "main", app)
        def review(sha, token):
            return dict(mode="vm" if sha == code else "docs", verification=1, required=2,
                        tree=git("rev-parse", sha + "^{tree}"))
        with patch.multiple(lb, ROOT=repo, STATE=self.root, ORIGIN=str(repo),
                            VERSIONS=self.root / "versions", review=review,
                            current=lambda: app), \
                patch.object(lb.ctl, "authenticate"), patch.object(lb.agent, "recover") as recover, \
                patch.object(lb, "validate") as validate, patch.object(lb, "sign") as sign, \
                patch.object(lb, "publish") as publish, patch.object(lb, "package_for_main") as build:
            lb.VERSIONS.mkdir()
            git("remote", "add", "origin", str(repo))
            validate.side_effect = ValueError("Bad signature")
            with self.assertRaisesRegex(ValueError, "Bad signature"):
                lb.update(checkout, self.root, "identity")
            self.assertEqual(lb.clean(checkout), app)
            self.assertEqual(lb.processed(app), app)
            validate.side_effect = None
            for sha in (doc, again):
                self.assertIsNone(lb.update(checkout, self.root, "identity"))
                self.assertEqual(lb.clean(checkout), sha)
                self.assertEqual(lb.processed(app), sha)
                self.assertEqual(lb.processed(code), code)
            recover.assert_not_called()
            build.assert_not_called()
            publish.assert_not_called()
            sign.assert_not_called()
            build.return_value = ("archive", "digest", "main")
            with patch.object(lb, "unpack"):
                self.assertEqual(lb.update(checkout, self.root, "identity"), code)
            build.assert_called_once()
            sign.assert_called_once()
            publish.assert_called_once_with(code, app, "identity")
            lb.checkpoint(code, app, dict(mode="docs", tree=git("rev-parse", "HEAD^{tree}"),
                                          required=2, verification=1))
            with self.assertRaises(ValueError):
                lb.processed(app)

class StarterChecks(unittest.TestCase):
    def test_observer_checks_signer_before_launch(self):
        with tempfile.TemporaryDirectory() as folder:
            base = Path(folder).resolve()
            app = base / "FreeSCP.app"
            starter = base / "FreeSCP Starter.app"
            starter.mkdir()
            (base / "settings.json").write_text(lb.json.dumps({"identity": "A"*40}))
            with patch.object(lb, "STATE", base), patch.object(lb, "APP", app), \
                 patch.object(lb.sp, "run") as processes, patch.object(lb, "command") as cmd:
                processes.return_value.returncode = 1
                lb.observe()
                cmd.assert_not_called()
                processes.return_value.returncode = 0
                lb.observe()
                self.assertEqual(cmd.call_count, 2)
                self.assertEqual(cmd.call_args_list[0].args[0], "/usr/bin/codesign")
                self.assertIn("de.xsigns.freescp.starter", cmd.call_args_list[0].args[-2])
                self.assertIn("A"*40, cmd.call_args_list[0].args[-2])
                self.assertEqual(cmd.call_args.args, (starter / "Contents/MacOS/FreeSCPStarter", "--observe"))
                cmd.reset_mock()
                cmd.side_effect = ValueError("untrusted starter")
                lb.observe()
                cmd.assert_called_once()
                cmd.reset_mock()
                starter.rename(base / "different")
                starter.symlink_to(base / "different")
                lb.observe()
                cmd.assert_not_called()
