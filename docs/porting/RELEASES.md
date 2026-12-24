# FreeSCP fork release overview

Applies to [anli-xsigns/FreeSCP](https://github.com/anli-xsigns/FreeSCP) only. This is a desktop application. An artifact is not evidence of an installed version.

| Channel | macOS universal and Linux x86_64 / aarch64 | Evidence and pending decisions |
|---|---|---|
| Live | No confirmed installation or release in this fork | [Fork releases](https://github.com/anli-xsigns/FreeSCP/releases), checked 2026-12-24 UTC. No verified rollback package. |
| Staging | [RC-51649839763.1](https://github.com/anli-xsigns/FreeSCP/actions/runs/51649839763) packaged, no installation confirmed | [Staging runs](https://github.com/anli-xsigns/FreeSCP/actions/workflows/staging.yml). Record installed digest, device, UTC time and smoke result before marking active. |
| Next live candidate | None approved | The packaged RC awaits device acceptance. Signing, migration review, rollback and explicit live authorization remain open. |

## RC-51649839763.1 · 2026-12-24 19:25:13 UTC

[Commit 8b6f67c2f](https://github.com/anli-xsigns/FreeSCP/commit/8b6f67c2f84fef3955a758d0fbcf608907ca1d87)
contains the CI pilot, Intel compatibility fix and App integration from [PR 1](https://github.com/anli-xsigns/FreeSCP/pull/1).
This pilot introduces no storage migration. No live baseline or rollback package has been verified.
All three files matched the [candidate manifest](STAGING-CHECK.md) locally on 2026-12-24 at 19:27 UTC.
The [independent VM check](https://github.com/anli-xsigns/FreeSCP/runs/159651508731) passed for both
architectures. The [Linux feature suite](https://github.com/anli-xsigns/FreeSCP/actions/runs/51649839763/job/159652909803)
passed 630 cases and skipped the macOS-only Keychain case.

| Package | SHA-256 |
|---|---|
| FreeSCP-Linux-x86_64.AppImage | `5d6e8892b3dde9f7574db6de1d6cca9f27dd51a7404e9a5599cca09f728ed508` |
| FreeSCP-Linux-aarch64.AppImage | `484ebdd8e6df20d574471a8d9d6a9f1767e522547ce807fcd7e1612c3ee1c5ee` |
| FreeSCP-macOS-unsigned.tar | `2bfb2cce1eb0ac4641d3bb94178815b084e3a8ce362a88700f791e3159bf5f51` |

## Checks and approval

Open PRs against this fork's main. Both `FreeSCP required` and [FreeSCP verification](GITHUB-APP.md) are required. Markdown-only changes in the root and docs still need an App scope check alongside Actions scope tests and whitespace validation. Known platform scripts select one build. Other paths require both platforms. Existing Linux container feature diagnostics are advisory outside PRs. Native tests, SSH tests on Linux and launch checks gate their respective builds.

For technical acceptance, enable GitHub auto-merge on the specific ready PR after reviewing its scope. For human acceptance record the approved commit and evidence first. Recheck after any push. Required checks and reviews apply in both cases. Do not bypass protections. Never push pilot branches to upstream.

## Desktop staging and rollback

1. Batch accepted changes on main. Prepare a [VM package check](GITHUB-APP.md) for that SHA. Supply its ID on the staging runs page and select **Run workflow** on main once per batch. The run pins its commit, serializes staging, verifies the VM digest and builds and tests the Linux packages. No tag or release upload is involved.
2. Open the successful RC summary. Record its URL, UTC timestamp, SHA and SHA256SUMS in the table. Download the two Linux artifacts and add the local VM package in its named folder and check the manifest with `sha256sum -c SHA256SUMS`. Keep each pending RC separately through acceptance. Retain verified copies before Actions expiry.
3. On authorized test machines compare the installed build to the package, launch in an isolated profile, verify version and sample file transfer. Record results per platform. macOS artifacts are unsigned. Signing and notarization require separate approval and another digest and smoke test.
4. Before proposing live, link the diff from the previous confirmed commit, migration notes, staging evidence and a tested previous package. If storage changes, test representative writes and reopening with the previous version on copied data. Restore the previous verified package and backed-up profile if necessary. Without a known rollback, record a first-release recovery plan and get approval.
5. Live requires a separate decision for the exact build. Existing Linux release tags/manual release uploads and the macOS release script are outside staging.
