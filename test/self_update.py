#!/usr/bin/env python3
"""Tests self-update on a running device, against releases served from this computer:

    test/self_update.py <good.bin> <older.bin> <hang.bin> <good-unsigned.bin>

good.bin is signed and newer than the running firmware (say 1.0.1), older.bin is signed and older (0.9.0), and hang.bin
is signed and newer still (1.0.2) but never finishes starting, so it must go back. good-unsigned.bin is good.bin before
signing. The device must be running the firmware these were built from, at an older version than good.bin.

It refuses each bad release with nothing changed, goes back from hang.bin and won't take it again, and ends up running
good.bin, installed through the MCP tools. Afterwards it puts the settings and the face back; reinstall the firmware
you started with (pio run -t ota) to undo the update.
"""
import hashlib
import http.server
import json
import pathlib
import socket
import subprocess
import sys
import threading
import time

URL = "http://espbuddy.local/"
good, older, hang, unsigned = (pathlib.Path(p).read_bytes() for p in sys.argv[1:5])
failures = 0


def describe(firmware):
    app = firmware[32:288]
    return app[16:48].split(b"\0")[0].decode()


def call(path, body=None, method=None, timeout=15):
    more = (["--json", json.dumps(body)] if body is not None else []) + (["-X", method] if method else [])
    for _ in range(90):
        r = subprocess.run(["curl", "-s", "-m", str(timeout), *more, URL + path], capture_output=True, text=True)
        if r.returncode == 0 and r.stdout:
            return json.loads(r.stdout)
        time.sleep(2)
    sys.exit(f"The device does not answer {path}")


def check(ok, what):
    global failures
    failures += not ok
    print("ok  " if ok else "FAIL", what, flush=True)


def mcp(tool):
    reply = call("mcp", {"jsonrpc": "2.0", "id": 1, "method": "tools/call", "params": {"name": tool, "arguments": {}}}, timeout=20)
    result = reply.get("result", {})
    return result.get("content", [{}])[0].get("text", json.dumps(reply)), result.get("isError", False)


# Releases served from here. /f/ serves a file whole, /cut/ stops half way through it.
files, manifests = {"good": good, "older": older, "hang": hang, "unsigned": unsigned}, {}
files["altered"] = bytearray(good)
files["altered"][len(good) // 2] ^= 1
files["altered"] = bytes(files["altered"])


class Releases(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        kind, _, name = self.path.strip("/").partition("/")
        if kind == "m" and name in manifests:
            body = json.dumps(manifests[name]).encode()
        elif kind in ("f", "cut") and name in files:
            body = files[name]
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        try:
            self.wfile.write(body if kind != "cut" else body[: len(body) // 2])
        except (BrokenPipeError, ConnectionResetError):
            pass  # the device stopped reading, as it should when it refuses a release
        if kind == "cut":
            self.close_connection = True

    def log_message(self, *args):
        pass


probe = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
probe.connect((socket.gethostbyname("espbuddy.local"), 80))
here = probe.getsockname()[0]
probe.close()
server = http.server.ThreadingHTTPServer(("0.0.0.0", 0), Releases)
threading.Thread(target=server.serve_forever, daemon=True).start()
base = f"http://{here}:{server.server_address[1]}"


def release(name, file, version=None, size=None, path="f"):
    data = files[file]
    manifests[name] = {"version": version or describe(data), "build": "test", "url": f"{base}/{path}/{file}",
                       "size": size or len(data), "sha256": hashlib.sha256(data).hexdigest(), "notes": f"Test release {name}"}
    return f"{base}/m/{name}"


def point_at(name):
    call("api/settings", {"update_manifest": f"{base}/m/{name}"}, "PATCH")
    return call("api/update/check", {}, timeout=20)


def install_refused(name, words, what):
    """Installs the release, which must fail with `words` and leave the running build alone."""
    before = call("api/update")
    started = call("api/update/install", {})
    if isinstance(started.get("error"), dict):
        check(words in started["error"]["message"], f"{what}: {started['error']['message']}")
        return
    for _ in range(120):
        time.sleep(1)
        u = call("api/update")
        if u["state"] not in ("downloading", "installing"):
            break
    check(u["state"] == "error" and words in u["error"] and u["build"] == before["build"], f"{what}: {u['error'] or u['state']}")


settings, shown = call("api/settings"), call("api/state")
running = call("api/update")
print(f"Running {running['running']} ({running['build']}); serving releases from {base}", flush=True)
assert describe(good) > running["running"] > describe(older), "good.bin must be newer than the running firmware, older.bin older"
call("api/settings", {"auto_update": False}, "PATCH")  # only the installs this asks for
try:
    u = point_at("missing")
    check(u["state"] == "error" and "no release" in u["error"], f"a missing manifest: {u['error']}")

    release("broken", "good")
    del manifests["broken"]["sha256"]
    u = point_at("broken")
    check(u["state"] == "error" and not u["available"], f"a manifest without a SHA-256: {u['error']}")

    release("older", "older")
    u = point_at("older")
    check(u["state"] == "idle" and not u["available"] and u["latest"]["version"] == describe(older), "an older release isn't offered")
    install_refused("older", "up to date", "and won't install")

    release("disguised", "older", version=describe(good))
    point_at("disguised")
    install_refused("disguised", "isn't the one the release names", "an older build named as a newer one")

    release("unsigned", "unsigned")
    point_at("unsigned")
    install_refused("unsigned", "", "an unsigned build")

    release("altered", "altered")
    point_at("altered")
    install_refused("altered", "", "a build changed after signing")

    release("wrong size", "good", size=len(good) - 16)
    manifests["wrong-size"] = manifests.pop("wrong size")
    point_at("wrong-size")
    install_refused("wrong-size", "isn't the size", "a download of another size than the manifest's")

    release("cut", "good", path="cut")
    u = point_at("cut")
    check(u["available"], f"offers {describe(good)}")
    install_refused("cut", "stopped part way", "a download cut off half way")
    u = call("api/update/check", {}, timeout=20)
    check(u["available"] and u["state"] == "available", "offers it again after the next check")

    release("hang", "hang")
    u = point_at("hang")
    build = u["build"]
    check(u["available"], f"offers {describe(hang)}, which never finishes starting")
    call("api/update/install", {})
    captions = set()
    for _ in range(40):  # downloads, restarts, then 20 seconds of trial and back
        time.sleep(1)
        r = subprocess.run(["curl", "-s", "-m", "3", URL + "api/state"], capture_output=True, text=True)
        if r.returncode == 0 and r.stdout:
            captions.add(json.loads(r.stdout).get("caption") or "")
    check(any(c.startswith("Updating…") for c in captions), f"shows its progress: {sorted(c for c in captions if c)[:4]}")
    time.sleep(30)
    u = call("api/update")
    check(u["build"] == build and u["running"] == running["running"], f"goes back to {u['running']} ({u['build']})")
    check(u["failed_version"] == describe(hang) and not u["available"], f"remembers that {u['failed_version']} failed")
    call("api/update/check", {}, timeout=20)  # it starts again without knowing the release
    text, error = mcp("install_update")
    check(error and "failed on this Buddy before" in text, f"won't install it again: {text}")

    release("good", "good")
    point_at("good")
    text, error = mcp("check_for_updates")
    check(not error and describe(good) in text, f"check_for_updates: {text}")
    text, error = mcp("install_update")
    check(not error and "Installing" in text, f"install_update: {text}")
    time.sleep(25)
    for _ in range(60):
        u = call("api/update", timeout=5)
        if u["running"] == describe(good) and u.get("last_update"):
            break
        time.sleep(3)
    check(u["running"] == describe(good), f"runs {u['running']} ({u['build']})")
    check((u.get("last_update") or {}).get("version") == describe(good), f"says what brought it: {u.get('last_update')}")
    text, error = mcp("check_for_updates")
    check(not error and "up to date" in text, f"then check_for_updates: {text}")
finally:
    call("api/settings", {k: settings[k] for k in ("auto_update", "update_manifest")}, "PATCH")
    call("api/express", {k: shown[k] for k in ("character", "state", "intensity", "caption", "caller") if k in shown})
    server.shutdown()
print(failures, "failures")
sys.exit(failures > 0)
