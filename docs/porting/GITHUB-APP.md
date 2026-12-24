# FreeSCP VM verification

The private FreeSCP VM anli-xsigns App (6382434) is installed only on
anli-xsigns/FreeSCP. It reads contents, metadata and PRs and writes checks.
It has no webhook, repository write permission or runner. The operator starts
each check. Keep the App key in ~/.config/freescp-checks/app.pem (0600 in a
0700 directory) on the trusted Mac. Never put it in a checkout, Actions secret,
artifact, log or guest. The registration helper is only for initial provisioning.
For key rotation install a new key locally, test it and revoke the prior key.

## Verify a PR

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
changes require the operator check but skip the VM. External changes requiring
macOS use hosted CI. Review the hosted workflow and its actual jobs first.
Only reviewed internal changes from the owner may use a local guest.
A second fresh guest rechecks the package from a VM build. This cannot detect
deliberately dishonest application tests. Never approve untrusted source.

Keep both checks strict, including for admins. FreeSCP required is bound to
GitHub Actions (15368), FreeSCP verification to the private App (6382434).
The Actions VM job waits up to ten minutes for evidence. For an outage, fix
the cause, repeat the controller run and retry failed Actions jobs. Review the
new IDs after every change. Missing evidence blocks merge. To retire the App,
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
