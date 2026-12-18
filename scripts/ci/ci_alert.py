#!/usr/bin/env python3
"""CI failure alerts: a release build (Jetstream / beta / stable) that does not publish must be
seen within the hour, not found days later by a user still on the old build.

usage:
  ci_alert.py fail TAG [--job NAME=RESULT ...] [--logs DIR ...]   release-gate refused TAG
  ci_alert.py recover TAG                                          release-gate published TAG
  ci_alert.py stale                                                jetstream.yml, every 6 h
  add --dry-run to print instead of posting / touching the tracking issue.

Where an alert goes (each one optional; neither configured = printed only):
  - Discord: secret DISCORD_CI_ALERTS_WEBHOOK (a PRIVATE channel; never #jetstream: the text
    carries compiler output). Variable DISCORD_CI_ALERTS_MENTION: who is pinged, as Discord
    mention text ("<@userid>", "<@&roleid>", several separated by spaces).
  - Forgejo: one open tracking issue titled TRACK_TITLE (labels bug + priority/critical), a
    comment per failure, closed with a comment by the next published release. Uses TOKEN.

`fail` adds the first error lines of the failed jobs: the build jobs tee their make output to
<tree>/.ci-logs/<run id>-<step>.log (same runner host), and --logs names those directories.

`stale` covers what the gate never sees (a cancelled or timed-out run, a gate that did not
start): the newest jetstream-* tag with no published release and no run still going for it
alerts again every 6 h until it is fixed; a published newest tag closes the tracking issue.

Never fails the calling job: every error here is printed as a ::warning:: and exits 0.
env: RELEASE_API (.../api/v1/repos/<owner>/<repo>), TOKEN, GITHUB_SERVER_URL,
     GITHUB_REPOSITORY, GITHUB_RUN_ID (for the run link)
"""
import glob
import json
import os
import re
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import release_lookup as rl  # noqa: E402

TRACK_TITLE = "CI: release build failing"
TRACK_LABELS = ("bug", "priority/critical")
ERROR_RE = re.compile(r"(error:|FAILED:|fatal error|::error::|^FAIL\b|\bFAIL\s+source|Error \d+|undefined reference)")
ANSI_RE = re.compile(r"\x1b\[[0-9;]*[A-Za-z]")
MAX_ERR_LINES = 12
DISCORD_LIMIT = 1900


def run_url():
    server = os.environ.get("GITHUB_SERVER_URL", "").rstrip("/")
    repo, run = os.environ.get("GITHUB_REPOSITORY", ""), os.environ.get("GITHUB_RUN_ID", "")
    return f"{server}/{repo}/actions/runs/{run}" if server and repo and run else ""


def error_lines(dirs, run_id):
    """First error lines of this run's step logs in `dirs` (paths shortened to the repo tree)."""
    out = []
    for d in dirs:
        for path in sorted(glob.glob(os.path.join(d, f"{run_id}-*.log"))):
            step = os.path.basename(path)[len(run_id) + 1:-4]
            try:
                with open(path, errors="replace") as f:
                    for ln in f:
                        ln = ANSI_RE.sub("", ln).rstrip()
                        ln = re.sub(r"^\S+Z ", "", ln)  # runner timestamp
                        if not ERROR_RE.search(ln):
                            continue
                        ln = re.sub(r"/srv/ci/[^/\s]+/", "", ln)
                        item = f"[{step}] {ln[:300]}"
                        if item not in out:
                            out.append(item)
                        if len(out) >= MAX_ERR_LINES:
                            return out
            except OSError:
                continue
    return out


def discord(text, dry):
    hook = os.environ.get("DISCORD_CI_ALERTS_WEBHOOK", "")
    mention = os.environ.get("DISCORD_CI_ALERTS_MENTION", "").strip()
    if mention:
        text = mention + " " + text
    if len(text) > DISCORD_LIMIT:
        text = text[:DISCORD_LIMIT - 20] + "\n... (truncated)"
    if dry or not hook:
        print(("(dry run) " if dry else "::warning::no DISCORD_CI_ALERTS_WEBHOOK: ") + "Discord alert:\n" + text)
        return
    users = re.findall(r"<@!?(\d+)>", mention)
    roles = re.findall(r"<@&(\d+)>", mention)
    body = json.dumps({"content": text, "allowed_mentions": {"parse": [], "users": users, "roles": roles}}).encode()
    for _ in range(5):
        req = urllib.request.Request(hook + "?wait=true", data=body, method="POST",
                                     headers={"Content-Type": "application/json",
                                              "User-Agent": "DiscordBot (https://slipstreamviewer.org, 1)"})
        try:
            with urllib.request.urlopen(req, timeout=30):
                print("posted the CI alert to Discord")
                return
        except urllib.error.HTTPError as e:
            if e.code == 429:
                time.sleep(float(json.loads(e.read() or b"{}").get("retry_after", 2)) + 0.25)
                continue
            # never print the webhook URL (it carries a token)
            print(f"::warning::CI alert post failed: HTTP {e.code}")
            return
    print("::warning::CI alert post failed: rate limited")


def tracking_issue(api, token):
    q = urllib.parse.quote(TRACK_TITLE)
    for i in rl.api_json(api, token, f"/issues?state=open&type=issues&limit=50&q={q}") or []:
        if i.get("title") == TRACK_TITLE:
            return i
    return None


def track(api, token, text, dry, close=False):
    """Comment on (or open) the tracking issue; close=True only touches an existing one."""
    if dry or not token:
        print(("(dry run) " if dry else "::warning::no TOKEN: ") + f"tracking issue {'close' if close else 'update'}:\n{text}")
        return
    issue = tracking_issue(api, token)
    if close:
        if issue:
            rl.api_json(api, token, f"/issues/{issue['number']}/comments", "POST", {"body": text})
            rl.api_json(api, token, f"/issues/{issue['number']}", "PATCH", {"state": "closed"})
            print(f"closed tracking issue #{issue['number']}")
        return
    if issue:
        rl.api_json(api, token, f"/issues/{issue['number']}/comments", "POST", {"body": text})
        print(f"commented on tracking issue #{issue['number']}")
        return
    labels = {l["name"]: l["id"] for l in rl.api_json(api, token, "/labels?limit=100") or []}
    body = ("Opened by scripts/ci/ci_alert.py: a release build did not publish. Each further failure "
            "comments here; the next published release closes it.\n\n" + text)
    new = rl.api_json(api, token, "/issues", "POST",
                      {"title": TRACK_TITLE, "body": body, "labels": [labels[n] for n in TRACK_LABELS if n in labels]})
    print(f"opened tracking issue #{new['number']}")


def cmd_fail(api, token, tag, jobs, log_dirs, dry):
    bad = [f"{n}: {r or 'unknown'}" for n, _, r in (j.partition("=") for j in jobs) if r != "success"]
    errs = error_lines(log_dirs, os.environ.get("GITHUB_RUN_ID", "none"))
    url = run_url()
    head = f"**{tag} did not publish.**"
    parts = [head]
    if bad:
        parts.append("Jobs: " + ", ".join(bad))
    if url:
        parts.append(url)
    if errs:
        parts.append("```\n" + "\n".join(errs) + "\n```")
    elif not bad:
        parts.append("Every job succeeded but the release is incomplete: see the release-gate log.")
    text = "\n".join(parts)
    discord(text, dry)
    track(api, token, text, dry)


def cmd_recover(api, token, tag, dry):
    if not dry and token and not tracking_issue(api, token):
        print("no open CI tracking issue: nothing to recover")
        return
    text = f"**{tag} published**: release builds are passing again."
    discord(text, dry)
    track(api, token, text, dry, close=True)


def version_key(tag):
    return [int(x) for x in re.findall(r"\d+", tag)]


def cmd_stale(api, token, dry):
    tags, page = [], 1
    while True:
        batch = rl.api_json(api, token, f"/tags?limit=50&page={page}") or []
        tags += [t["name"] for t in batch if re.match(r"^jetstream-\d+\.\d+\.\d+\.\d+$", t["name"])]
        if len(batch) < 50:
            break
        page += 1
    if not tags:
        print("no jetstream tags")
        return
    newest = max(tags, key=version_key)
    rel = rl.find_release(api, token, newest)
    if rel is not None and not rel.get("draft"):
        print(f"newest Jetstream {newest} is published")
        cmd_recover(api, token, newest, dry)
        return
    runs = (rl.api_json(api, token, "/actions/tasks?limit=50") or {}).get("workflow_runs", [])
    going = [r for r in runs if r.get("head_branch") == newest and r.get("status") in ("running", "waiting", "queued", "blocked")]
    if going:
        print(f"newest Jetstream {newest} is still building ({len(going)} job(s) going)")
        return
    state = "a draft" if rel is not None else "missing"
    text = (f"**Jetstream is stuck: {newest} never published** (its release is {state} and no run is building it). "
            "Users stay on the last published Jetstream until a new tag passes the release gate. "
            "Fix main, then the next 6-hourly run tags it (or delete the draft + tag and re-tag).")
    discord(text, dry)
    track(api, token, text, dry)


def main(argv):
    args = argv[1:]
    dry = "--dry-run" in args
    args = [a for a in args if a != "--dry-run"]
    if not args or args[0] not in ("fail", "recover", "stale"):
        print(__doc__, file=sys.stderr)
        return 0
    api, token = os.environ.get("RELEASE_API", ""), os.environ.get("TOKEN", "")
    cmd = args[0]
    if cmd == "stale":
        cmd_stale(api, token, dry)
        return 0
    if len(args) < 2:
        print(__doc__, file=sys.stderr)
        return 0
    tag, jobs, logs = args[1], [], []
    it = iter(args[2:])
    for a in it:
        if a == "--job":
            jobs.append(next(it, ""))
        elif a == "--logs":
            logs.append(next(it, ""))
    if cmd == "fail":
        cmd_fail(api, token, tag, jobs, logs, dry)
    else:
        cmd_recover(api, token, tag, dry)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv))
    except Exception as e:  # an alert must never fail the job it reports on
        print(f"::warning::ci_alert: {type(e).__name__}: {e}")
        sys.exit(0)
