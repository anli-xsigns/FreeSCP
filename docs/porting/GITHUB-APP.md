# FreeSCP VM verification

The private FreeSCP VM anli-xsigns App (6382434) is installed only on
anli-xsigns/FreeSCP. It reads contents, metadata and PRs and writes checks.
It has no webhook, repository write permission or runner. A per-user LaunchAgent polls outbound over HTTPS. Keep the App key in ~/.config/freescp-checks/app.pem (0600 in a
0700 directory) on the trusted Mac. Never put it in a checkout, Actions secret,
artifact, log or guest. The registration helper is only for initial provisioning.
For key rotation install a new key locally, test it and revoke the prior key.

## Automatic PR checks

Install from an independently reviewed checkout on the trusted Mac, using its
full commit ID. Stop the previous installation before upgrading. Keep the VM
home private and outside the checkout. Use the existing offline inputs from
[the VM setup](LOCAL-MACOS-VM.md).

```sh
python3 -IB .github/freescp/install.py "$REVIEWED_SHA" --vm "$VM_HOME"
launchctl print "gui/$(id -u)/de.xsigns.freescp.verify"
state="$HOME/.config/freescp-checks/agent"
ls -l "$state/heartbeat"
tail "$state/agent.log"
```

The installer copies five pinned files into a private Git repository. It fetches
merge refs without checking them out. Merging a PR cannot update the installed
code. The agent runs at login and every 30 seconds while logged in and awake.
Passes are serialized. On wake the next pass reconciles open non-draft PRs
against main, including updates. A matching successful App proof skips work.

Ordinary owner PRs from this repository can change Markdown under docs or at
the root and regular C-family sources in selected native directories. Automatic
trust assumes the owner is the only writer. The agent checks collaborator
permissions and the PR author and repository IDs. Audit deploy keys and other
write integrations separately. PR authorship alone cannot identify the pusher.
External macOS work stays on hosted CI. The agent waits for the hosted check
for ordinary external changes. Never run external code in the local guest.
Tests, build inputs, workflows, unexpected paths and file modes require review.

For a sensitive internal PR, independently check the diff and both parents of
the GitHub test merge. The log gives the key (number-base-head) and the prefix
(pr:number:base:merge:mode). After review, use the exact values below. New
commits or a changed merge invalidate this grant. For exceptional external PRs
review hosted results and use manual verification.

```sh
printf '%s\n' "$prefix" > "$state/approve-$key"
```

Each revision gets at most three build attempts, with minimum retry delays
of 60 and 120 seconds from the preceding start. The next pass cleans up
interrupted automatic clones using recorded VM names. Leave 30 GiB free.
Inspect check-ID logs and the private agent log after failures. The heartbeat
records a completed poll, not build success. After fixing a persistent error,
move only the matching attempts-key-merge file aside to reset its budget.
Preserve staging evidence when archiving old output.

To stop or upgrade, wait until idle, then run

```sh
plist="$HOME/Library/LaunchAgents/de.xsigns.freescp.verify.plist"
launchctl bootout "gui/$(id -u)" "$plist"
mv "$plist" "$state/disabled-$(date +%s).plist"
```

Keep the old installation for rollback. To restore it, move the saved plist
back and run `launchctl bootstrap "gui/$(id -u)" "$plist"`. Manual checks
remain available while stopped. No release or auto-merge is started by the agent.

## Verify a PR manually

Review the exact base and head, including workflows, build scripts and tests.
Use the trusted controller from an independently reviewed checkout. Never run
a PR's copy of the controller. The local operator is part of the trust boundary.
Use the reviewed VM driver in the same Git repository (a linked worktree works).
The controller pins driver, guest and offline dependency hashes. New tools or
dependencies require review before changing those hashes. Keep the local Tart
installation and cache private. No privileged agent listens for PR events.

From the directory containing the worktrees, with VM_HOME set to the dedicated
directory containing tart.app, home and inputs/deps.tar.gz, run

```sh
python3 -IB "$TRUSTED/.github/freescp/controller.py" --vm "$VM_HOME" \
  --driver "$TOOLS/native/scripts" --pr "$PR" --base "$BASE" --head "$HEAD"
```

Both revisions must be full reviewed commit IDs. GitHub supplies the synthetic
merge commit. The controller checks both parents and rechecks the live refs
before reporting. It publishes FreeSCP verification on the PR head with the
base, merge SHA, PR number and result digest. Documentation and Linux-only
changes skip the VM. External changes requiring
macOS use hosted CI. Review the hosted workflow and its actual jobs first.
Only approved internal owner changes may use a local guest.
A second fresh guest rechecks the package from a VM build. This cannot detect
deliberately dishonest application tests. Never approve untrusted source.

Keep both checks strict, including for admins. FreeSCP required is bound to
GitHub Actions (15368), FreeSCP verification to the private App (6382434).
The Actions VM job waits up to one hour for evidence. If the Mac is offline
longer, the agent still reconciles the PR when back online. Retry expired
Actions jobs after the App succeeds. The App has no Actions write permission. Missing evidence blocks merge. To retire the App,
first restore and verify mandatory hosted macOS checks, then remove the App
requirement, uninstall the App and revoke its credentials.

## Prepare desktop staging

Run the controller with the same VM and driver arguments and only --base
set to the reviewed current main SHA. Copy the resulting numeric check ID
into package_check when dispatching staging.yml on main. The workflow
checks the App, check name, commit and digest before starting Linux builds.
The macOS tar stays in VM_HOME/check-ID/build. Save it in the candidate
directory as FreeSCP-macOS-unsigned/FreeSCP-macOS-unsigned.tar alongside
the downloaded Linux artifacts. Run shasum -a 256 -c on the RC manifest
from this directory. Keep all three verified files through acceptance.
No device deployment or release is authorized by this process.

## Personal build after a main merge

The optional per-user LaunchAgent `de.xsigns.freescp.local-build` polls main
every 61 seconds while the Mac is awake and the user is logged in. It shares
the PR agent's VM lock. It processes squash merges in order, including merges
missed while offline. Both App IDs, both successful checks, the PR base and
head, the synthetic merge parents and the resulting Git tree must match.
When GitHub returns an empty list of associated PRs, the updater may use
a single trailing PR number in the squash subject to query the fork directly.
The PR must be closed and merged at that exact commit. All checks above
still apply. An API error, conflicting association or ambiguous hint stops
the update.
Only ordinary owner changes qualify without review. A matching reviewed
internal VM grant also authorizes the resulting identical tree. For an
exceptional merge, review the entire change before writing the full Git tree
ID to `approve-<full-main-SHA>` in the service directory. This grant cannot
replace either check or allow a different tree.

The Code checkout must be clean on main, with the exact fork origin. The
updater never stashes, cleans or resets it. Fast-forward refuses to overwrite
ignored files. When the App verified the identical Git tree in two guests, the
updater looks only in the directory for that check ID. It verifies the test merge,
cleanup markers, manifest and SHA-256 of a private snapshot against the App proof
before unpacking. A mismatch stops publication. A missing VM archive or a Linux or
hosted check uses a fresh two-guest build. The installed result.json records source
`pr` or `main`, both check IDs and the actual package hash.

For a verified docs check, every changed path must also be a regular,
non-executable Markdown file at the repository root or under docs/. The
updater validates the installed app and signing identity, advances Code and
atomically records both the processed commit and the unchanged app commit in
`last-doc.json`. No VM, signing, publication or restart prompt is needed.
The status file tracks processed main. The managed app link identifies the
actual build. A contradictory proof or an invalid app stops the update.
The next code merge resumes from the processed commit and retains the real
app as its fallback.

Fresh builds use the pinned controller, VM driver, guest and offline
dependencies in a separate repository. No checkout build command or application
test runs on the host. After both guests pass, the Mac signs the bundled plugins,
frameworks and app with the configured personal identity. It checks the signature,
leaf certificate and bundle ID before atomically switching the application link.
The private key stays in Keychain. No staging, release, notarization or upload
occurs. Code may be ahead of the installed app after a build failure.

The macOS Share extension accepts up to 32 regular files with distinct names.
Enable FreeSCP in the macOS sharing settings. The extension stages the files
in its sandbox and opens the containing app for confirmation. No upload
starts in the extension. Pin `native/ui-qt/share/share.entitlements` together
with the reviewed local signer before processing a bundle containing
`FreeSCPShare.appex`. The signer checks both architectures and signs the
extension separately before signing the app.

### Setup

Install only from a reviewed checkout with the existing PR service configured.
Start with Code clean at the same known-good main revision as the signed
baseline. The installer reads FREESCP_SIGN_IDENTITY once from the ignored
native/build/CMakeCache.txt, copies the baseline and pins its own files to
the reviewed commit. A later PR cannot automatically replace those files.

```sh
python3 -IB .github/freescp/install_local.py "$REVIEWED_SHA" \
  --code "$CODE" --vm "$VM_HOME" --baseline "$SIGNED_APP"
state="$HOME/.config/freescp-checks/local-build"
launchctl print "gui/$(id -u)/de.xsigns.freescp.local-build"
cat "$state/status"
tail "$state/service.log"
```

### Stable Sidebar launcher

A new installation creates a signed real application at
`~/Applications/FreeSCP Starter.app`. For an existing installation, first
verify the reviewed local main commit, then run the following once from
the clean fork checkout with the signing identity available.

    python3 -IB .github/freescp/install_starter.py "$REVIEWED_SHA"

Pin **FreeSCP Starter.app** in Sidebar. If the old pin points to an individual
version or to FreeSCP.app, remove just that pin in Sidebar after verifying
the new one. The starter stays in place. No operation edits Sidebar or Dock
preferences. Keep the starter when switching versions. The regular
`~/Applications/FreeSCP.app` symlink continues to point to the selected build.

For old services, review and update the trusted local_build.py from the same
commit while the agent is stopped. Do not rerun the full installer. The new
service invokes the starter in observer mode on a local polling cycle even
when no package has changed. It checks a single graphical managed session,
compares the signed versions and, for equal versions, numeric build IDs.
The offer is recorded per running process and target version. A different
commit alone does not trigger a switch. Choosing Später or pressing Escape
keeps the session. Only explicit confirmation requests normal termination.
If there is no confirmed exit in 60 seconds, reopen the starter yourself.
The starter waits for the standard Quit event reply, respects cancellation
and rechecks the managed target and signer before opening it.

Run the URL regression only in a fresh disposable macOS VM with a signed
starter and two signed noninteractive GUI test packages already staged in
separate managed versions directories, before creating the application link.
Supply absolute paths without trailing slashes. The test adds a slash on the
second pass, checks the process path, checks that the starter exited without
an alert, and requests a regular quit after each launch.

    bash .github/freescp/test_starter_guest.sh --disposable-guest "$APP1" "$APP2"

### Recovery and rollback

The agent retries transient errors. After three build attempts, check
`$VM_HOME/check-main-<SHA>-*/build` and the independent guest log. Fix the
cause and move the corresponding attempts file aside. A blocked merge holds
later ones in the queue. Dirty checkouts resume automatically once clean.
Keep at least 30 GiB free. Versions and logs remain local. Never remove a
running bundle or the targets of the active and previous links.

Wait for an idle interval before stopping. For rollback, stop the updater,
quit the active app normally and open the previous verified version.

```sh
plist="$HOME/Library/LaunchAgents/de.xsigns.freescp.local-build.plist"
launchctl bootout "gui/$(id -u)" "$plist"
open "$state/previous.app"
```

Move the plist outside LaunchAgents to disable login startup permanently.
For a temporary stop, resume with `launchctl bootstrap "gui/$(id -u)" "$plist"`.
For a service or certificate upgrade, preserve the stopped service directory,
plist and managed symlink under backup names, then install again with a
fresh reviewed baseline. Keep the PR service and branch protection enabled.
