"""One-time private GitHub App registration. Keep the key outside every checkout."""
import html
import json
import os
from pathlib import Path
import re
import secrets
import time
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import parse_qs, urlsplit
from urllib.request import Request, urlopen

os.umask(0o077)
home = Path.home() / ".config" / "freescp-checks"
home.mkdir(parents=True, exist_ok=True, mode=0o700)
if home.is_symlink() or home.stat().st_mode & 0o077 or (home / "app.pem").exists():
    raise SystemExit("Use a private directory without an existing key")
state = secrets.token_urlsafe(32)
start = "/" + secrets.token_urlsafe(18)
done = False


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass  # Never log a callback URL.

    def do_GET(self):
        global done
        if self.headers.get("Host") != address:
            return self.send_error(403)
        url = urlsplit(self.path)
        params = parse_qs(url.query)
        if self.path == start:
            manifest = dict(name="FreeSCP VM anli-xsigns", public=False,
                            url="https://github.com/anli-xsigns/FreeSCP",
                            redirect_url=f"http://{address}/complete",
                            default_events=[],
                            default_permissions={"checks": "write", "contents": "read",
                                                 "pull_requests": "read"})
            page = (f'<form action="https://github.com/settings/apps/new?state={state}" method="post">'
                    f'<input type="hidden" name="manifest" value="{html.escape(json.dumps(manifest))}">'
                    '<p>Private FreeSCP VM App for anli-xsigns. Read contents and pull requests. '
                    'Write checks. No webhooks.</p><button>Register on GitHub</button></form>')
        elif url.path == "/complete" and params.get("state") == [state]:
            code = params.get("code", [""])[0]
            if not re.fullmatch("[a-zA-Z0-9_-]+", code):
                return self.send_error(400)
            try:
                req = Request("https://api.github.com/app-manifests/" + code + "/conversions",
                              method="POST", data=b"", headers={"Accept": "application/vnd.github+json"})
                with urlopen(req, timeout=30) as result:
                    app = json.load(result)
                if app["owner"]["id"] != 8227996:
                    raise ValueError("Wrong GitHub account")
                with (home / "app.pem").open("x") as key:
                    key.write(app["pem"])
                meta = {k: app[k] for k in ("id", "slug", "client_id")}
                (home / "app.json").write_text(json.dumps(meta))
                print("Registered", app["id"], app["slug"], flush=True)
                page = (f'<a href="https://github.com/apps/{app["slug"]}/installations/new">'
                        'Install for anli-xsigns/FreeSCP only</a>')
                done = True
            except Exception as exc:
                print("Registration error", type(exc).__name__, flush=True)
                return self.send_error(502)
        else:
            return self.send_error(404)
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Referrer-Policy", "no-referrer")
        self.send_header("Content-Security-Policy", "default-src 'none'; frame-ancestors 'none'")
        self.end_headers()
        self.wfile.write(page.encode())


with HTTPServer(("127.0.0.1", 0), Handler) as server:
    address = f"127.0.0.1:{server.server_port}"
    print(f"http://{address}{start}", flush=True)
    server.timeout = 5
    deadline = time.monotonic() + 3600
    while not done and time.monotonic() < deadline:
        server.handle_request()
