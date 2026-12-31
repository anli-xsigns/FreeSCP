# Fork updates

FreeSCP uses the GitHub release API for anli-xsigns/FreeSCP. The existing
startup check remains optional and runs at most once per day. A separate,
default-off preference enables automatic download and replacement at clean
exit. The manual dialog also offers to quit after verification. No updater
forces a restart. A canceled editor prompt, unfinished jobs, shutdown timeout
or quitting before download completion leaves the installed copy alone.
A pending download is temporary and will be checked again on a future launch.

## Readiness and release approval

Production readiness is open. The fork has no approved update fingerprint.
A default build can query the release catalog. It cannot install updates.
Configuration fails for malformed or unapproved public keys, including test
keys. No build parameter can approve its own key.

1. Have the release maintainer verify the public Ed25519 key through an
   independent trusted channel. Review the SHA-256 of its lowercase ASCII
   hex (64 digits, no newline) in `native/ui-qt/updatekey.cmake` in a separate
   fork PR. Keep signing credentials outside the build and the repository.
2. Configure the candidate with the approved public value. Check for
   `FSC_UPDATE_APPROVED 1` in generated buildinfo.h. A fingerprint match
   alone does not establish release readiness.
3. In disposable installations run `ctest --test-dir native/build -R '^update(key|package)$' --output-on-failure`.
   Record the revision, channel, version, architecture and approval record.
   Before release also verify real candidate signatures, the clean shutdown
   of the full application, successful launch and recovery on each platform.
   Use the existing installation route for managed and portable copies.
4. To withdraw a release, stop distribution and remove its catalog entry.
   Disable automatic installation and discard pending downloads before
   continuing. If trust is revoked, distribute a replacement through a
   trusted independent route. Existing installations retain their embedded
   key until replaced. Removing the fingerprint affects future builds.
5. For manual recovery, stop the application, preserve both copies and
   verify the previous copy independently. Move the failed copy aside,
   restore the verified previous copy to its original path, then confirm
   the reported version and inspect profiles and pending work before resuming.

### Isolated evidence for FSC-342 (2026-12-31)

The 1.0.0 test harness on macOS arm64 in a disposable VM and Linux arm64
in an offline container verified temporary assets for v99.0.0,
v99.0.0-beta.21 and v99.0.0-dev.22. The tests rejected incorrect origin,
platform, signature and older versions, exercised opt-in and busy/exit
guards, restored the initial bytes after a failed start and switched to
99.0.0 after a clean Qt event-loop exit. The test key existed only in
memory. The macOS fixture used ad-hoc code signing. The Linux fixture was
a test executable. No live release or user installation was involved.
Production keys, full release binaries and a live distribution service
remain outside this evidence.

## Package contract

Only a user-owned FreeSCP.app or AppImage directly in ~/Applications is
eligible. Managed and portable copies use their existing installation route.
The default build has no release trust key. A release maintainer must supply
the 32-byte public Ed25519 key in hex via FREESCP_UPDATE_KEY at CMake configure
time. Never supply a private key. Version checks also work without a key.

Use tag vX.Y.Z and one release asset per platform, with the architecture
spelling returned by QSysInfo::buildCpuArchitecture(), for example
FreeSCP-linux-x86_64.AppImage or FreeSCP-macos-arm64.zip. The ZIP must
contain FreeSCP.app at its root and pass codesign verification. The GitHub
asset label contains the base64 Ed25519 signature of the following bytes,
with LF after both lines.

    https://github.com/anli-xsigns/FreeSCP/releases/download/<tag>/<asset filename>
    <lowercase hexadecimal SHA-256 of the asset>

The downloader checks exact origin, platform, version and size (up to 512 MiB).
A single HTTPS redirect to GitHub release asset storage is permitted.
The signature is verified again before unpacking. The staged executable
must report the expected version with --version --json before and after
atomic exchange. Failure after replacement swaps the original back.
The previous copy remains alongside the installation under a .previous.app
or .previous.AppImage suffix. Keep it until the new application has started
successfully, then move it aside before the next update. An existing backup
prevents another replacement. A crash after exchange leaves both copies
available. Profiles and queues are outside the exchanged paths.

## Isolated checks

CTest updatepackage signs temporary executable fixtures with a disposable key,
checks rejection paths, simulates a startup failure at the final path, and checks
the installed version. On macOS the fixture is an ad-hoc signed app bundle.
tests/updatehttps.py exercises the real Qt check on loopback with an ephemeral
TLS certificate. Scripted fixtures cannot trigger package installation.
No test release or signing credentials are required.

## Channels and build numbers

Preferences → Environment previews the selected update channel. Stable is
the default. Beta includes Stable and Beta. Dev includes all three. Selection
is local and independent of installation consent. About shows the installed
channel separately. Switching channels never installs a lower build.

All channels share one request for up to 100 releases from the fork.
For a given X.Y.Z version use monotonically increasing numeric build IDs
across channels. Use vX.Y.Z-build.N for Stable, vX.Y.Z-beta.N for Beta
or vX.Y.Z-dev.N for Dev. Mark only Beta and Dev as GitHub prereleases.
Plain vX.Y.Z is a Stable release without a build number and ranks below
numbered builds of that same version. Drafts, conflicting prerelease flags,
malformed versions and nonpositive build IDs are ignored.

Set FREESCP_BUILD_CHANNEL and FREESCP_BUILD at configuration time.
Numbered packages must report the matching channel and build. Asset
signatures include the full tag. Pending updates are rechecked against
the saved channel on exit.

## Version history

About → Version history selects the installed version and shows bundled notes
even offline. A successful update check adds the compatible releases in its
catalog for this session. Review changes in the update dialog lists the installed
version and intervening newer builds on the selected channels. Release notes
are plain text. Only the explicit GitHub button opens a validated fork tag.
