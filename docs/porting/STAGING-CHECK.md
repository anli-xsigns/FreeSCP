# Verify a FreeSCP desktop candidate

Choose a successful [Desktop staging run](https://github.com/anli-xsigns/FreeSCP/actions/workflows/staging.yml) on main. Copy the run ID and the attempt number from its RC summary. For example, for `RC-123.1` use `run=123` and `attempt=1`. Use a fresh directory for each candidate.

```sh
repo=anli-xsigns/FreeSCP
gh run view "$run" -R "$repo" --attempt "$attempt" --json headSha,conclusion,url
gh run download "$run" -R "$repo" -p 'FreeSCP-*' -p "RC-$run.$attempt"
cat "RC-$run.$attempt/candidate.md"
shasum -a 256 -c "RC-$run.$attempt/SHA256SUMS"
```

Confirm the commit matches the summary and all three packages report `OK`. Stop if any package is missing or differs. The checksums cover the extracted AppImages and the unsigned macOS tar, not the Actions ZIP files.

Record the run link, attempt, UTC time and package hashes in the release overview. Keep device smoke results and live approval separate from package verification.
