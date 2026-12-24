# Offline macOS verification for the FreeSCP fork

This is a manual local test of a reviewed commit in an ephemeral Apple Silicon guest.
It has no GitHub runner registration, webhook, upload, signing step or merge permission.
Keep the controller checkout and the offline dependencies trusted. Never invoke the
controller from a PR checkout or run arbitrary forks. Fetched history proves reachability
only. Review the actual commit before selecting it.

## Prepare once

Use an Apple Silicon Mac with hardware virtualization, sufficient storage for a 50 GB
base disk and clone writes, and Tart 2.43.0 on PATH. Check its release checksum and
notarization. Use a private, dedicated TART_HOME on APFS. The first pull needs internet
on the host. The guest has no internet access.

```sh
export TART_HOME="$HOME/.freescp-tart"
mkdir -p -m 700 "$TART_HOME"
export TART_NO_AUTO_PRUNE=1
tart pull ghcr.io/cirruslabs/macos-sequoia-base@sha256:9221c8e58f8c16d20571fd17ea6ede7655cfb0256a9a5efc947bf81280949738
```

The [base image](https://github.com/cirruslabs/macos-image-templates) supplies the
Tart guest agent, Rosetta, CMake and Command Line Tools. Treat it and its publisher as
part of the trusted toolchain. Never sign in to the VM. Do not boot the base itself.
Use a dedicated cache containing only the two universal dependency trees prepared by
`native/scripts/deps-macos.sh` in a trusted build environment. Keep credentials, home
directories, package manager caches, local app sources and other builds out of it.

```sh
COPYFILE_DISABLE=1 tar czf deps.tar.gz -C "$DEPS" qt/6.8.3/macos openssl
shasum -a 256 deps.tar.gz
```

Record this digest at preparation time and supply the known value for later runs.
The digest detects changes. Dependency provenance needs independent verification
before using this for a required check.

## Run and stop

From the trusted checkout, fetch only the configured fork. Use a full reviewed SHA
reachable from a fetched origin branch. Use new output directories outside the checkout.

```sh
git fetch origin
python3 -B native/scripts/test_macos_vm.py
python3 -B native/scripts/macos-vm.py "$SHA" "$OUT/probe" --probe
python3 -B native/scripts/macos-vm.py "$SHA" "$OUT/build" --deps "$DEPS_ARCHIVE" --sha256 "$KNOWN_SHA256"
(cd "$OUT/build" && test -f success && shasum -a 256 -c SHA256SUMS)
```

Both runs check that a marker from a prior boot is absent, then write it. Neither VM
receives directory mounts, clipboard, audio or USB accessories. The only virtual NIC
terminates on a local datagram socket with no forwarding peer. The controller checks
the guest for mounts, a host-only canary, private paths, network reachability and
Rosetta. It transfers three inputs through Tart exec with checksums. Git archive
excludes the working tree and .git. The controller stores the package as opaque data.
Never extract or execute guest output automatically on the host.

Inspect inputs.json, tart.log, build.log, SHA256SUMS, removed and success. A probe
does not produce a package. Keep any package required for acceptance. A partial
directory without success is never a successful result. The driver defaults to a
3600 second timeout. Set --timeout in seconds or press Ctrl-C to stop. SIGTERM and
SIGHUP also trigger cleanup. Cleanup checks the exact generated name against Tart's
local VM inventory. After power loss or SIGKILL, compare vm-name against
`tart list --source local` and stop and delete only that disposable clone with
`tart stop NAME --timeout 3` and `tart delete NAME` in the same TART_HOME.
For complete removal retire the dedicated image cache and dependency archive after
checking there are no other users. No GitHub configuration needs reverting.

## Decision for FSC-001

Keep `FreeSCP required` on GitHub Actions with its current app binding. A local tar,
log, user status, label or comment cannot establish who ran the tests or what was
tested. A failed or missing required macOS job must still block the merge.
The local tool is suitable for diagnostics. It cannot attest to its own integrity.

A future alternative would require a separate trusted controller and a GitHub App
installed only on anli-xsigns/FreeSCP. Use a manually selected internal PR, an
independently reviewed immutable test harness, pinned dependency provenance and
fixed build/test commands. A PR can change its build script, replace test binaries
or forge output. Keep the verifier separate from the build guest, repeat independent
package checks in a clean guest, and never grant a guest access to signing or App
credentials. Keep external PRs on GitHub-hosted CI.

1. Resolve the PR through GitHub. Check repository IDs, main as base, head SHA, base
   SHA and synthetic merge SHA. Fetch and verify the exact merge tree in a dedicated
   repository. The current CLI deliberately only selects fetched origin branches.
2. Bind the evidence to those IDs, the run nonce, toolchain and harness digests, test
   results and package hash. Re-read the PR before reporting. Discard stale results,
   including after a base update. Keep failures, missing evidence, cancellations and
   timeouts blocking. Do not use skipped or neutral as failure states.
3. Have only the trusted controller create a separate check run via the App with
   Checks write and read access to the necessary PR metadata and contents. Restrict
   its source by App ID in branch protection. A workflow modified by a PR must not
   be able to bypass that independent requirement. Handle documentation-only and
   hosted-only paths with an independent trusted policy before making it mandatory.
4. First run in advisory mode. Test forged names and app IDs, replay, fork PRs,
   stale SHAs, failed tests and service loss. Any future change to the Actions gate
   needs a reviewed policy and a separate rollout. An additional check alone cannot
   make a failed Actions gate pass. Roll back to the working hosted gate before
   removing an independent requirement.

References are GitHub's [check runs API](https://docs.github.com/en/rest/checks/runs)
and [required check semantics](https://docs.github.com/en/pull-requests/how-tos/merge-and-close-pull-requests/troubleshooting-required-status-checks).

## Local verification on 2026-12-24 UTC

Controller 9ae91eb59c23f8a3cd0023865aaf5c3450086c51 built the reviewed
[pilot commit](https://github.com/anli-xsigns/FreeSCP/commit/1c0a810c0b2ce0ac0561af0585ff49944d4034e2)
with Tart 2.43.0, Sequoia 15.7.7 (24G720), Apple Clang 17 and CMake 4.5.1.
The guest had 6 CPUs and 8 GiB of RAM. Local input and output digests were:

| SHA-256 | File |
|---|---|
| `998a93f754786c9c44948a853250286338de8778120c48d5b8d1cd9690a73f30` | Git source archive |
| `1b5ec504435c51b057bf488dd671381e8ec4f8aff15de217475ca921ca3b7f89` | Offline Qt and OpenSSL archive |
| `b64dfff6294a3b951aaa72d3c0bd9f00df2b8558d7a0743b9d83a00d9c76e7f1` | Local FreeSCP-macOS-unsigned.tar |

Both clones passed the fresh marker, host path, share and network tests. IPv4 had only
loopback routes and the virtual Ethernet interface was down. The package passed five
native CTest cases, four Intel tests under Rosetta and launch and harness checks on
both architectures. Both deployment targets were 12.0. The host independently
matched the guest package digest. Real disposable clones were removed after normal
completion, guest exit 17, SIGTERM and a command timeout. Six simulated driver tests
also passed. These results apply to the local package only. No GitHub check or
release was issued by the controller.
