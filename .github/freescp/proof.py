"""Fail-closed verifier shared by the PR and staging workflows."""
import json
import os
import re
import time
import urllib.request

REPO = "anli-xsigns/FreeSCP"
API = "https://api.github.com/repos/" + REPO
APP_ID = 6382434
NAME = "FreeSCP verification"
STAGING = "FreeSCP staging package"


def require(value, message):
    if not value:
        raise ValueError(message)


def verify(check, app, name, head, prefix):
    require(check["app"]["id"] == app and check["name"] == name, "wrong app or check")
    require(check["head_sha"] == head, "wrong commit")
    require(check["status"] == "completed" and check["conclusion"] == "success", "no success")
    evidence = check["external_id"]
    require(evidence.startswith(prefix + ":"), "wrong run or merge")
    digest = evidence[len(prefix)+1:]
    require(re.fullmatch("[a-f0-9]{64}", digest), "invalid digest")
    return digest


def get(path):
    req = urllib.request.Request(API + path, headers={
        "Authorization": "Bearer " + os.environ["GH_TOKEN"],
        "Accept": "application/vnd.github+json"})
    with urllib.request.urlopen(req, timeout=20) as response:
        return json.load(response)


def main():
    env = os.environ
    require(env["GITHUB_REPOSITORY"] == REPO, "wrong repository")
    app = APP_ID
    sha = env["GITHUB_SHA"]
    if env["GITHUB_EVENT_NAME"] == "workflow_dispatch":
        number = int(env["PACKAGE_CHECK"])
        print(verify(get(f"/check-runs/{number}"), app, STAGING, sha, "main:" + sha))
        return
    require(env["GITHUB_EVENT_NAME"] == "pull_request", "unexpected event")
    with open(env["GITHUB_EVENT_PATH"]) as event:
        pr = json.load(event)["pull_request"]
    head = pr["head"]["sha"]
    prefix = f'pr:{pr["number"]}:{pr["base"]["sha"]}:{sha}:vm'
    deadline = time.monotonic() + 3600
    while time.monotonic() < deadline:
        result = get(f"/commits/{head}/check-runs?app_id={app}&check_name=FreeSCP%20verification&filter=latest")
        checks = [c for c in result["check_runs"] if c["app"]["id"] == app and c["name"] == NAME]
        if checks:
            latest = max(checks, key=lambda c: c["id"])
            if (latest.get("external_id") or "").startswith(prefix + ":") and latest["conclusion"] == "success":
                print(verify(latest, app, NAME, head, prefix))
                return
        time.sleep(20)
    raise TimeoutError("Missing VM attestation. Check the Mac agent and retry the failed job.")


if __name__ == "__main__":
    main()
