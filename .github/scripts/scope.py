"""Classify both sides of renames via git diff --no-renames -z."""
import sys


def scope(paths):
    linux = mac = False
    for path in paths:
        if path.endswith(b".md") and (b"/" not in path or path.startswith(b"docs/")):
            continue
        if path in {b"native/scripts/build-linux.sh", b"native/scripts/package-linux.sh",
                    b".github/workflows/linux.yml", b".github/workflows/linux-build.yml"}:
            linux = True
        elif path in {b"native/scripts/build-macos-universal.sh", b"native/scripts/deps-macos.sh",
                      b".github/workflows/macos.yml"}:
            mac = True
        else:
            return True, True
    return linux, mac


if __name__ == "__main__":
    paths = sys.stdin.buffer.read().split(b"\0")
    if paths.pop() != b"":
        raise SystemExit("Expected NUL-delimited diff")
    linux, mac = scope(paths)
    print(f"linux={str(linux).lower()}")
    print(f"mac={str(mac).lower()}")
