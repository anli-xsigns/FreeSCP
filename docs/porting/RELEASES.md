# FreeSCP fork release overview

Applies to [anli-xsigns/FreeSCP](https://github.com/anli-xsigns/FreeSCP) only. This is a desktop application. An artifact is not evidence of an installed version.

| Channel | macOS universal and Linux x86_64 / aarch64 | Evidence and pending decisions |
|---|---|---|
| Live | No confirmed installation or release in this fork | [Fork releases](https://github.com/anli-xsigns/FreeSCP/releases), checked 2026-12-24 UTC. No verified rollback package. |
| Staging | No device version confirmed | [Staging runs](https://github.com/anli-xsigns/FreeSCP/actions/workflows/staging.yml). Record installed digest, device, UTC time and smoke result before marking active. |
| Next live candidate | None approved | A successful RC summary identifies packages for acceptance. Signing, migration review, rollback and explicit live authorization remain open. |

## Checks and approval

Open PRs against this fork's main. Both `FreeSCP required` and [FreeSCP verification](GITHUB-APP.md) are required. Root and docs Markdown only run scope tests and whitespace validation. Known platform scripts select one build. Other paths require both platforms. Existing Linux container feature diagnostics are advisory outside PRs. Native tests, SSH tests on Linux and launch checks gate their respective builds.

For technical acceptance, enable GitHub auto-merge on the specific ready PR after reviewing its scope. For human acceptance record the approved commit and evidence first. Recheck after any push. Required checks and reviews apply in both cases. Do not bypass protections. Never push pilot branches to upstream.

## Desktop staging and rollback

1. Batch accepted changes on main. Prepare a [VM package check](GITHUB-APP.md) for that SHA. Supply its ID on the staging runs page and select **Run workflow** on main once per batch. The run pins its commit, serializes staging, verifies the VM digest and builds and tests the Linux packages. No tag or release upload is involved.
2. Open the successful RC summary. Record its URL, UTC timestamp, SHA and SHA256SUMS in the table. Download the two Linux artifacts and add the local VM package in its named folder and check the manifest with `sha256sum -c SHA256SUMS`. Keep each pending RC separately through acceptance. Retain verified copies before Actions expiry.
3. On authorized test machines compare the installed build to the package, launch in an isolated profile, verify version and sample file transfer. Record results per platform. macOS artifacts are unsigned. Signing and notarization require separate approval and another digest and smoke test.
4. Before proposing live, link the diff from the previous confirmed commit, migration notes, staging evidence and a tested previous package. If storage changes, test representative writes and reopening with the previous version on copied data. Restore the previous verified package and backed-up profile if necessary. Without a known rollback, record a first-release recovery plan and get approval.
5. Live requires a separate decision for the exact build. Existing Linux release tags/manual release uploads and the macOS release script are outside staging.
