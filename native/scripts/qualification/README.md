# Offline package qualification

Use trusted fork inputs only. These tests never publish or notarize. Install
two distinct builds into disposable directories. The previous build is a
fixture until an actual supported predecessor exists. Replacement and rollback
exercise verified file installation, not a signed update feed. The Linux
desktop entry is a fixture. macOS uses a portable profile and a private
Applications folder, without registering host integrations.

## Linux

Use gh api repos/anli-xsigns/FreeSCP/actions/artifacts/ID and the same endpoint
with /zip to obtain ID.json and ID.zip directly from the fork for each build.
Use fresh private storage for these files. Check that the workflow run was
successful and its test-merge tree matches the desired commit before running.
The checker verifies the IDs, source repository, PR head, architecture and
GitHub digest. The local JSON files and logs must be protected as trusted inputs.

From this directory build Dockerfile for linux/arm64 and linux/amd64 as
freescp-runtime:199-arm64 and freescp-runtime:199-amd64. On Apple Silicon
also build Dockerfile.emulated for linux/amd64 as freescp-runtime:199-emulated
and append --qemu for x86_64. Run once for each ARCH (aarch64, x86_64).

    python3 check-linux.py DIR ARCH OLD_ID OLD_PR_HEAD NEW_ID NEW_PR_HEAD > DIR/ARCH.log

Ubuntu 24.04 containers have no shared host folders, Internet access, system
Qt or compiler. They use a temporary loopback SSH account and an offscreen
GUI. The CLI reads a saved profile before and after replacement and rollback.
A damaged file must fail the installation digest check.

## macOS

Use the isolated Tart base configured for macos-vm.py and trusted ditto ZIPs with
a signed FreeSCP.app at the root. Match each external offscreen plugin to
the Qt version and signing requirements of its bundle. OUT must be new.
The host verifies both signatures and checks the candidate with stapler
(which may contact Apple) and Gatekeeper. The offline guest verifies the
installed signatures and prints hashes of the exact ZIPs it unpacked.
Keep verification.json next to probe. It binds the host checks to the
candidate ZIP and the completed guest log. Use a guest with Rosetta.

    python3 check-mac.py OLD_ZIP NEW_ZIP OLD_OFFSCREEN_PLUGIN NEW_OFFSCREEN_PLUGIN OUT > manifest.json
    python3 report.py DIR OUT/fixture.tgz OUT/probe OLD_TEST_MERGE NEW_TEST_MERGE

Run the report only after the test commands exit successfully. The last two
arguments are full build commits, distinct from the PR heads. Retain logs and
hashes together. Missing evidence, an unavailable architecture or a missing
stapled ticket fails the report. A passing fixture report is not release
authorization or an independent authentication of local logs. Release
candidates also need the actual signed distribution checksum and approval.
