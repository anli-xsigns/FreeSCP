# Verify a FreeSCP desktop candidate

Choose a successful [Desktop staging run](https://github.com/anli-xsigns/FreeSCP/actions/workflows/staging.yml) on main. Copy the run ID and the attempt number from its RC summary. For example, for `RC-123.1` use `run=123` and `attempt=1`. Use a fresh directory for each candidate. Set `VM_HOME` to the trusted local cache and `check` to the numeric VM check ID recorded in the RC summary.

```sh
repo=anli-xsigns/FreeSCP
gh run view "$run" -R "$repo" --attempt "$attempt" --json headSha,conclusion,url
gh run download "$run" -R "$repo" -p 'FreeSCP-*' -p "RC-$run.$attempt"
cat "RC-$run.$attempt/candidate.md"
mkdir FreeSCP-macOS-unsigned
cp "$VM_HOME/check-$check/build/FreeSCP-macOS-unsigned.tar" FreeSCP-macOS-unsigned/
shasum -a 256 -c "RC-$run.$attempt/SHA256SUMS"
```

Confirm the commit matches the summary and all three packages report `OK`. Stop if any package is missing or differs. The checksums cover the extracted AppImages and the local unsigned macOS tar. Keep the package and manifest together. A digest alone cannot restore a missing local file.

Record the run link, attempt, UTC time and package hashes in the release overview. Keep device smoke results and live approval separate from package verification.

## Local rehearsal · 2026-12-24 14:49 UTC

[Commit 1c0a810c0](https://github.com/anli-xsigns/FreeSCP/commit/1c0a810c0b2ce0ac0561af0585ff49944d4034e2) combined the two [Linux PR artifacts](https://github.com/anli-xsigns/FreeSCP/actions/runs/51607399797) with a locally built unsigned Universal app. Five native tests, four Rosetta tests and launch checks on both architectures passed. The staging manifest and the independent checksum check passed for all three files. These hashes apply only to this rehearsal. GitHub staging requires a separate successful run on main.

| Rehearsal package | SHA-256 |
|---|---|
| FreeSCP-Linux-x86_64.AppImage | `d20344dbcb8624a75df9df7e6964b0aa2bc7272a483ffe9f8160673593775961` |
| FreeSCP-Linux-aarch64.AppImage | `f062179ffe4f001f7bd9aa4e6bfa382e69e2f45c68bc7759933c3c5742d0610e` |
| FreeSCP-macOS-unsigned.tar | `fb9911e5ee5717bc54ce2bcfeba3258bcaeaf8a3b7efe737be18dcb6983140f3` |
