from scope import scope

assert scope([b"readme.md", b"docs/porting/STATUS.md"]) == (False, False)
assert scope([b"native/scripts/package-linux.sh"]) == (True, False)
assert scope([b"native/scripts/deps-macos.sh", b"docs/a.md"]) == (False, True)
assert scope([b"native/scripts/deps-macos.sh", b"native/scripts/build-linux.sh"]) == (True, True)
for path in (b"source/core/File.cpp", b"unknown", b"native/new.md", b".github/workflows/pr.yml"):
    assert scope([path, b"docs/renamed.md"]) == (True, True)
