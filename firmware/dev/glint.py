#!/usr/bin/env python3
"""Glint, the dev tool: a page on this computer for trying MAGPIE builds on an MPC Sample, and for measuring synths
against recordings of the real thing.

    make glint                  from firmware/. It builds the page's copy of MAGPIE first
    make glint ARGS=--pretend   with a pretend MPC Sample, to see how it works without one

It only answers this computer (127.0.0.1), and only the page it opened: it can build and run programs, so nothing else
should be able to ask. The unit is reached over SSH, through the USB cable. It needs nothing but Python and what MAGPIE
is built with. dev/README.md has the rest.
"""
import argparse
import json
import os
import queue
import re
import secrets
import shlex
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import threading
import time
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import unquote

import tweak

HERE = Path(__file__).resolve().parent
FIRMWARE = HERE.parent
MODULES = FIRMWARE / "modules"
PRESETS = FIRMWARE / "presets"
RECORDINGS = HERE / "recordings"  # yours, and git doesn't see them
REMEMBERED = HERE / "settings.json"  # nor this
SNAPSHOTS = HERE / "snapshots.json"
NAMES = HERE / "names.json"  # git does keep this one
MODULE_NAME = re.compile(r"[A-Za-z0-9_-]{1,11}\.(syn|efx|drm)")
PRESET_FILE = re.compile(r"[a-z0-9-]{2,24}\.preset")
SOUND_NAME = re.compile(r"[a-z]{2,12}|" + MODULE_NAME.pattern)  # an engine written in C++, or a file
RECORDING_NAME = re.compile(r"[\w .()#+-]{1,120}\.(wav|aif|aiff|flac|mp3|ogg|m4a)", re.I)
MOST = 200_000_000
HOURS = 4  # then the unit goes back to Akai's software by itself, in case this computer never comes back
TYPES = {".html": "text/html; charset=utf-8", ".js": "text/javascript; charset=utf-8", ".css": "text/css; charset=utf-8", ".wasm": "application/wasm", ".json": "application/json", ".woff2": "font/woff2"}

# Runs on the unit. MAGPIE is started again when a new build has just been sent, so changing builds doesn't go through
# Akai's software each time. When it stops for any other reason, so does this, and systemd starts Akai's software.
RUN = """#!/bin/sh
D=$(cd "$(dirname "$0")" && pwd)
export MAGPIE_LINK="$D/link"
while :; do
  rm -f "$D/again"
  "$D/magpie" > "$D/log" 2>&1 &
  pid=$!
  echo "$pid" > "$D/pid"
  wait "$pid"
  echo "MAGPIE stopped with code $?" >> "$D/log"
  [ -e "$D/again" ] || break
done
"""


class Trouble(Exception):
    """Something to tell whoever's at the page, in words they can use."""


def explain(text: str) -> str:
    text = text.strip()
    for sign, words in (
        ("Host key verification failed", "SSH doesn't know this unit yet. Run the same command in a terminal once, say yes to it, and come back."),
        ("REMOTE HOST IDENTIFICATION HAS CHANGED", "The unit's SSH key has changed since last time, which an update can do. Remove the old one with ssh-keygen -R and its address, then run the command in a terminal once."),
        ("Permission denied", "The unit wouldn't let SSH in. Check the key or the user in the command. A password can't be typed here, so it has to be a key."),
        ("timed out", "Nothing answered. Is the USB cable in, the unit on, and Developer Mode on?"),
        ("No route to host", "There's no way to the unit. Is the USB cable in, and Developer Mode on?"),
        ("Connection refused", "The unit is there, but it isn't taking SSH. Is Developer Mode on?"),
        ("Could not resolve", "That address doesn't lead anywhere. Check the SSH command."),
    ):
        if sign in text:
            return words
    return text.splitlines()[-1] if text else "The unit didn't say what went wrong."


class Unit:
    """The MPC Sample at the other end of the cable, or the pretend one."""

    def __init__(self, pretend: bool):
        self.pretend = pretend
        self.temp = tempfile.mkdtemp(prefix="magpie-") if pretend else None
        self.dir = self.temp or "/run/magpie-dev"  # RAM on the unit: nothing is written to its flash
        self.command = str(HERE / "pretend" / "ssh") if pretend else "ssh root@192.168.155.1"
        self.binary = FIRMWARE / "build/dev" / ("pretend" if pretend else "magpie")
        self.lock = threading.RLock()
        self.link = None
        self.about = "Not connected"
        self.state = "off"  # off, found, linked
        self.watching: set[queue.Queue] = set()
        if not pretend and REMEMBERED.exists():
            try:
                self.command = str(json.loads(REMEMBERED.read_text())["ssh"])
            except (ValueError, KeyError, TypeError):
                pass

    def argv(self) -> list[str]:
        parts = shlex.split(self.command)
        if not parts:
            raise Trouble("Type the SSH command that reaches your unit, like ssh root@192.168.155.1.")
        if Path(parts[0]).name in ("ssh", "ssh.exe") and not self.pretend:
            parts[1:1] = ["-o", "BatchMode=yes", "-o", "ConnectTimeout=6", "-o", "ServerAliveInterval=5", "-o", "ServerAliveCountMax=3"]
        return parts

    def ssh(self, line: str, send: bytes | None = None, wait: int = 60) -> str:
        env = {**os.environ, "PRETEND_DIR": self.temp} if self.temp else None
        try:
            r = subprocess.run([*self.argv(), line], input=send if send is not None else b"", capture_output=True, timeout=wait, env=env)
        except FileNotFoundError:
            raise Trouble(f"There's no program called {shlex.split(self.command)[0]} on this computer.") from None
        except subprocess.TimeoutExpired:
            raise Trouble("The unit stopped answering. Check the cable, then connect again.") from None
        if r.returncode:
            raise Trouble(explain(r.stderr.decode(errors="replace") or r.stdout.decode(errors="replace")))
        return r.stdout.decode(errors="replace")

    def tell(self, state: str, about: str) -> None:
        self.state, self.about = state, about
        self.pass_on(b"c", json.dumps({"state": state, "about": about}).encode())

    def pass_on(self, what: bytes, body: bytes) -> None:
        piece = what + struct.pack("<I", len(body)) + body
        for q in list(self.watching):
            try:
                q.put_nowait(piece)
            except queue.Full:  # that page has gone to sleep: it asks again when it wakes
                self.watching.discard(q)

    def connect(self) -> None:
        with self.lock:
            self.disconnect()
            self.tell("off", "Looking for the unit…")
            try:
                running = self.ssh("for u in ac50 magpie magpie-dev; do systemctl is-active $u.service || :; done", wait=20).split()
            except Trouble as e:
                self.tell("off", str(e))
                raise
            if not self.pretend:
                REMEMBERED.write_text(json.dumps({"ssh": self.command}, indent=1) + "\n")
            if running[2:3] == ["active"]:
                self.join()
            else:
                self.tell("found", "Connected. MAGPIE from the SD card is running" if running[1:2] == ["active"] else "Connected. Akai's software is running")

    def join(self, tries: int = 40) -> None:
        """Joins the running build's screen and controls."""
        env = {**os.environ, "PRETEND_DIR": self.temp} if self.temp else None
        for _ in range(tries):
            p = subprocess.Popen([*self.argv(), f"{self.dir}/magpie --link {self.dir}/link"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, env=env)
            first = p.stdout.read(5)
            if len(first) == 5:
                with self.lock:
                    self.link = p
                self.tell("linked", "Connected. Your build is running")
                threading.Thread(target=self.listen, args=(p, first), daemon=True).start()
                return
            p.wait()
            time.sleep(0.4)
        raise Trouble("MAGPIE started, but it never opened its link. The unit's log says more: " + self.log(3))

    def listen(self, p: subprocess.Popen, head: bytes) -> None:
        while len(head) == 5:
            n = struct.unpack("<I", head[1:])[0]
            body = p.stdout.read(n)
            if len(body) != n:
                break
            self.pass_on(head[:1], body)
            head = p.stdout.read(5)
        p.wait()
        with self.lock:
            mine = self.link is p
            if mine:
                self.link = None
        if mine:
            self.tell("off", "The link closed. Connect again to see what's running")

    def send(self, piece: bytes) -> None:
        with self.lock:
            if not self.link:
                raise Trouble("Your build isn't running on the unit yet.")
            try:
                self.link.stdin.write(piece)
                self.link.stdin.flush()
            except OSError:
                raise Trouble("The link to the unit closed.") from None

    def disconnect(self) -> None:
        with self.lock:
            p, self.link = self.link, None
        if p:
            p.terminate()
            p.wait()
        if self.state != "off":
            self.tell("off", "Not connected")

    def push(self, say) -> None:
        if not self.binary.exists():
            raise Trouble("There's no build to send yet. Press Build first.")
        with self.lock:
            p, self.link = self.link, None
        if p:
            p.terminate()
            p.wait()
        d = self.dir
        size = self.binary.stat().st_size
        say(f"Sending the build to the unit, {size / 1e6:.1f} MB\n")
        self.tell("found", "Sending your build")
        # a new name first, then swapped in: Linux won't write over a program that's running
        self.ssh(f"mkdir -p {d} && cat > {d}/magpie.new && chmod 755 {d}/magpie.new && mv -f {d}/magpie.new {d}/magpie", self.binary.read_bytes(), 120)
        self.ssh(f"cat > {d}/run.sh", RUN.encode())
        if self.ssh("systemctl is-active magpie-dev.service || :").strip() == "active":
            say("Restarting MAGPIE with it\n")
            self.ssh(f"p=$(cat {d}/pid); touch {d}/again; kill -TERM $p; n=0; while kill -0 $p 2>/dev/null && [ $n -lt 60 ]; do sleep 1; n=$((n + 1)); done", wait=90)
        else:
            say("Stopping Akai's software and starting MAGPIE\n")
            self.ssh("systemctl stop magpie.service 2>/dev/null; systemctl reset-failed magpie-dev.service 2>/dev/null; :", wait=120)
            self.ssh(f"rm -f {d}/link; systemd-run --unit=magpie-dev --collect -p RuntimeMaxSec={HOURS * 3600} "
                     "-p ExecStartPre='/usr/bin/systemctl stop ac50.service' -p ExecStopPost='/usr/bin/systemctl start ac50.service' "
                     f"/bin/sh {d}/run.sh", wait=120)
        self.join()
        say("It's running on the unit\n")

    def give_back(self) -> None:
        self.disconnect()
        self.ssh("systemctl stop magpie-dev.service", wait=120)
        self.tell("found", "Connected. Akai's software is starting")

    def log(self, lines: int = 200) -> str:
        return self.ssh(f"tail -n {lines} {self.dir}/log 2>/dev/null || echo 'Nothing yet.'")

    def close(self) -> None:
        if self.pretend:
            try:
                self.give_back()
            except Trouble:
                pass
            shutil.rmtree(self.temp, ignore_errors=True)
        else:
            self.disconnect()


class Jobs:
    """Testing, building and sending, one at a time, with everything they print."""

    def __init__(self, unit: Unit):
        self.unit, self.lock = unit, threading.Lock()
        self.text, self.doing, self.ended, self.count = "", "", "", 0
        self.process, self.stopping = None, False

    def say(self, s: str) -> None:
        self.text += s

    def make(self, *args: str) -> None:
        line = ["make", f"-j{max(2, os.cpu_count() or 2)}", *args]
        self.say("$ " + shlex.join(line) + "\n")
        self.process = subprocess.Popen(line, cwd=FIRMWARE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace", start_new_session=True)
        for out in self.process.stdout:
            if not re.match(r"(\S*g\+\+|\S*clang\+\+|c\+\+|\S*python\S* -m ziglang) .{40}", out):  # the compiler's own lines are a page each
                self.say(out)
        code = self.process.wait()
        self.process = None
        if self.stopping:
            raise Trouble("Stopped.")
        if code:
            raise Trouble("That didn't work. The reason is in the lines above.")

    def test(self) -> None:
        self.make("check")

    def build(self) -> None:
        for tool in ("gen_presets.py", "web_modules.py"):  # the files that have a copy of the synths in them
            r = subprocess.run([sys.executable, str(FIRMWARE.parent / "tools" / tool)], cwd=FIRMWARE, capture_output=True, text=True)
            self.say(r.stdout + r.stderr)
            if r.returncode:
                raise Trouble(f"{tool} didn't work. The reason is in the lines above.")
        self.make("dev-pretend" if self.unit.pretend else "dev-device", "dev-web")

    def push(self) -> None:
        self.unit.push(self.say)

    NAMES = {"test": "Testing", "build": "Building", "push": "Sending to the unit"}

    def start(self, what: list[str]) -> None:
        if not what or any(w not in self.NAMES for w in what):
            raise Trouble("I don't know that job.")
        if not self.lock.acquire(blocking=False):
            raise Trouble(f"{self.doing} already. Wait for it, or press Stop.")
        self.text, self.ended, self.stopping = "", "", False
        self.count += 1
        self.doing = self.NAMES[what[0]]
        threading.Thread(target=self.run, args=(what,), daemon=True).start()

    def run(self, what: list[str]) -> None:
        began = time.time()
        try:
            for w in what:
                if self.stopping:
                    raise Trouble("Stopped.")
                self.doing = self.NAMES[w]
                self.say(f"\n{self.doing}\n")
                getattr(self, w)()
            done = {"test": "The tests pass", "build": "It's built", "push": "It's running on the unit"}[what[-1]]
            self.ended = f"{done}. {time.time() - began:.0f} seconds."
        except Trouble as e:
            self.ended = f"{self.doing} failed. {e}" if not self.stopping else "Stopped."
        except Exception as e:  # noqa: BLE001  the page has to hear about it, whatever it was
            self.ended = f"{self.doing} failed. {type(e).__name__}: {e}"
        self.say("\n" + self.ended + "\n")
        self.doing = ""
        self.lock.release()

    def stop(self) -> None:
        self.stopping = True
        p = self.process
        if p:
            try:
                os.killpg(p.pid, signal.SIGTERM)
            except (ProcessLookupError, AttributeError):
                p.terminate()


class Page(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    unit: Unit
    jobs: Jobs
    key: str
    hosts: set[str]

    def log_message(self, *_):
        pass

    # -- answers
    def answer(self, body: bytes, kind: str = "application/json", code: int = 200) -> None:
        self.send_response(code)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def json(self, thing, code: int = 200) -> None:
        self.answer(json.dumps(thing).encode(), code=code)

    def body(self) -> bytes:
        n = int(self.headers.get("Content-Length") or 0)
        if n > MOST:
            self.close_connection = True
            raise Trouble("That file is too big.")
        return self.rfile.read(n)

    def handle_one(self, routes) -> None:
        """Only this page may ask: the name it was opened by has to be this computer's, and it has to know the key."""
        path = unquote(self.path.split("?")[0])
        if self.headers.get("Host") not in self.hosts:
            self.close_connection = True
            return self.answer(b"This only answers the computer it's running on.", "text/plain", 403)
        api = path.startswith("/api/")
        if api and not secrets.compare_digest(self.headers.get("X-Key") or "", self.key):
            self.close_connection = True
            return self.answer(b"Open the page again from the address in the terminal.", "text/plain", 403)
        try:
            for shape, do in routes:
                m = re.fullmatch(shape, path)
                if m:
                    return do(self, *m.groups())
            self.answer(b"There's nothing here.", "text/plain", 404)
        except Trouble as e:
            self.json({"trouble": str(e)}, 400)
        except (BrokenPipeError, ConnectionResetError):
            self.close_connection = True

    def do_GET(self):
        self.handle_one(self.GETS)

    def do_POST(self):
        self.handle_one(self.POSTS)

    def do_PUT(self):
        self.handle_one(self.PUTS)

    # -- the page itself
    def page(self) -> None:
        self.answer((HERE / "page/index.html").read_text(encoding="utf-8").replace("%KEY%", self.key).encode(), TYPES[".html"])

    def file(self, name: str) -> None:
        if "/" in name and not name.startswith("fonts/"):
            return self.answer(b"There's nothing here.", "text/plain", 404)
        at = {"wasi.js": FIRMWARE / "web/wasi.js", "magpie.wasm": FIRMWARE / "build/dev/web/magpie.wasm"}.get(name, HERE / "page" / name)
        if not at.is_file():
            return self.answer(b"There's nothing here.", "text/plain", 404)
        self.answer(at.read_bytes(), TYPES.get(at.suffix, "application/octet-stream"))

    # -- synths
    def everything(self) -> None:
        self.json({
            "modules": [{"file": p.name, "name": (re.search(r"^name\s+(.+)", t := p.read_text(encoding="utf-8"), re.M) or ["", p.stem.upper()])[1].strip(), "about": (re.search(r"^about\s+(.+)", t, re.M) or ["", ""])[1].strip(),
                         "from": bool(re.search(r"^from\s+[^\s=]", t, re.M))} for p in sorted(MODULES.iterdir()) if MODULE_NAME.fullmatch(p.name)],
            "ssh": self.unit.command, "pretend": self.unit.pretend, "state": self.unit.state, "about": self.unit.about, "job": self.jobs.count})

    @staticmethod
    def module_at(name: str) -> Path:
        if not MODULE_NAME.fullmatch(name):
            raise Trouble("A file's name is up to 11 letters, numbers, - or _, and then .syn, .efx or .drm.")
        return MODULES / name

    @staticmethod
    def sound(name: str) -> str:
        if not SOUND_NAME.fullmatch(name):
            raise Trouble("There's no sound with that name.")
        return name

    # -- the engines written in C++
    def code(self) -> None:
        built = FIRMWARE / "build/dev/web/numbers.json"
        found = tweak.find()
        found.pop("places")
        was = json.loads(built.read_text()) if built.exists() else {}
        self.json({**found, "same": was.get("shape") == found["shape"], "built": was.get("values", [])})

    def write_code(self) -> None:
        changes = {int(i): (str(c["was"]), float(c["to"])) for i, c in json.loads(self.body()).items()}
        if any(not 0 <= v < 1e7 for _, v in changes.values()):
            raise Trouble("A number has to be 0 or more, and less than ten million.")
        try:
            files = tweak.put(changes)
        except ValueError:
            raise Trouble("The code has changed on disk since this page read it, so I haven't written to it. Build, then reload the page.") from None
        for file, text in files.items():
            at = FIRMWARE / file
            part = at.with_suffix(".part")
            part.write_text(text, encoding="utf-8", newline="\n")
            part.replace(at)
        self.json({"files": sorted(files)})

    def read_module(self, name: str) -> None:
        at = self.module_at(name)
        if not at.is_file():
            raise Trouble(f"There's no {name}.")
        self.json({"text": at.read_text(encoding="utf-8"), "stamp": str(at.stat().st_mtime_ns)})

    def write_module(self, name: str) -> None:
        at, got = self.module_at(name), json.loads(self.body())
        if at.exists() and got.get("stamp") != str(at.stat().st_mtime_ns):
            raise Trouble(f"{name} has changed on disk since you opened it, so I haven't saved over it. Copy your text, then open it again.")
        self.json({"stamp": self.put_file(at, str(got["text"]))})

    # -- presets, a file for each sound
    def presets(self) -> None:
        inside = re.search(r"^BUILT_IN = \[(.*?)\]", (FIRMWARE.parent / "tools/gen_presets.py").read_text(encoding="utf-8"), re.M | re.S)
        self.json({"files": [{"file": p.name, "text": p.read_text(encoding="utf-8"), "stamp": str(p.stat().st_mtime_ns)} for p in sorted(PRESETS.glob("*.preset"))],
                   "inside": re.findall(r'"([^"]+)"', inside[1]) if inside else []})  # the sounds from files that come with MAGPIE: a preset can only be for one of those

    def write_presets(self, name: str) -> None:
        if not PRESET_FILE.fullmatch(name):
            raise Trouble("That isn't a name for a file of presets.")
        at, got = PRESETS / name, json.loads(self.body())
        text = str(got["text"])
        if at.exists() and got.get("stamp") != str(at.stat().st_mtime_ns):
            raise Trouble(f"{name} has changed on disk since this page read it, so I haven't saved over it. Reload the page to see what's there.")
        if not re.search(r"^from\s+\S", text, re.M):
            raise Trouble("A file of presets has to say which sound it's for, like: from LATTICE")
        self.json({"stamp": self.put_file(at, text)})

    @staticmethod
    def put_file(at: Path, text: str) -> str:
        part = at.with_suffix(at.suffix + ".part")  # whole, or not at all
        part.write_text(text if text.endswith("\n") else text + "\n", encoding="utf-8", newline="\n")
        part.replace(at)
        return str(at.stat().st_mtime_ns)

    # -- recordings
    def recordings(self, name: str) -> None:
        at = RECORDINGS / self.sound(name)
        notes = at / "notes.json"
        self.json({"files": sorted(p.name for p in at.iterdir() if RECORDING_NAME.fullmatch(p.name)) if at.is_dir() else [],
                   "notes": json.loads(notes.read_text()) if notes.exists() else {}})

    def recording(self, name: str, file: str) -> None:
        at = RECORDINGS / self.sound(name) / file
        if not RECORDING_NAME.fullmatch(file) or not at.is_file():
            raise Trouble("That recording isn't there any more.")
        self.answer(at.read_bytes(), "application/octet-stream")

    def keep_recording(self, name: str, file: str) -> None:
        self.sound(name)
        data = self.body()
        if not RECORDING_NAME.fullmatch(file):
            raise Trouble("Use a WAV, AIFF, FLAC, MP3, OGG or M4A file, with a plain name.")
        (RECORDINGS / name).mkdir(parents=True, exist_ok=True)
        (RECORDINGS / name / file).write_bytes(data)
        self.json({})

    def keep_notes(self, name: str) -> None:
        self.sound(name)
        data = json.loads(self.body())
        (RECORDINGS / name).mkdir(parents=True, exist_ok=True)
        (RECORDINGS / name / "notes.json").write_text(json.dumps(data, indent=1) + "\n")
        self.json({})

    # -- names people have given the numbers. These are kept with the code, so everyone has them
    def names(self) -> None:
        self.json(json.loads(NAMES.read_text(encoding="utf-8")) if NAMES.exists() else {})

    def keep_names(self) -> None:
        got = {str(k)[:400]: str(v)[:60] for k, v in json.loads(self.body()).items() if v}
        NAMES.write_text(json.dumps(got, indent=1, sort_keys=True, ensure_ascii=False) + "\n", encoding="utf-8")
        self.json({})

    def snapshots(self) -> None:
        self.json(json.loads(SNAPSHOTS.read_text(encoding="utf-8")) if SNAPSHOTS.exists() else {})

    def keep_snapshots(self) -> None:
        SNAPSHOTS.write_text(json.dumps(json.loads(self.body()), indent=1, ensure_ascii=False) + "\n", encoding="utf-8")
        self.json({})

    # -- jobs
    def job(self) -> None:
        self.jobs.start(json.loads(self.body())["what"])
        self.json({"job": self.jobs.count})

    def stop_job(self) -> None:
        self.body()
        self.jobs.stop()
        self.json({})

    def job_text(self, at: str) -> None:
        text = self.jobs.text
        self.json({"text": text[int(at):], "at": len(text), "doing": self.jobs.doing, "ended": self.jobs.ended, "job": self.jobs.count})

    # -- the unit
    def connect(self) -> None:
        self.unit.command = str(json.loads(self.body())["ssh"]).strip() if not self.unit.pretend else (self.body(), self.unit.command)[1]
        self.unit.connect()
        self.json({})

    def disconnect(self) -> None:
        self.body()
        self.unit.disconnect()
        self.json({})

    def give_back(self) -> None:
        self.body()
        self.unit.give_back()
        self.json({})

    def unit_log(self) -> None:
        self.json({"text": self.unit.log()})

    def to_unit(self) -> None:
        self.unit.send(self.body())
        self.json({})

    def from_unit(self) -> None:
        """Everything the unit says, for as long as the page is listening."""
        q: queue.Queue = queue.Queue(400)
        self.send_response(200)
        self.send_header("Content-Type", "application/octet-stream")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Transfer-Encoding", "chunked")
        self.end_headers()
        self.close_connection = True
        about = json.dumps({"state": self.unit.state, "about": self.unit.about}).encode()
        q.put(b"c" + struct.pack("<I", len(about)) + about)
        self.unit.watching.add(q)
        if self.unit.link:  # a page that's just opened needs the whole screen, and joining again sends it
            threading.Thread(target=self.rejoin, daemon=True).start()
        try:
            while q in self.unit.watching:
                try:
                    piece = q.get(timeout=10)
                except queue.Empty:
                    piece = b"n" + struct.pack("<I", 0)  # still here
                self.wfile.write(b"%x\r\n%s\r\n" % (len(piece), piece))
                self.wfile.flush()
        except OSError:
            pass
        finally:
            self.unit.watching.discard(q)

    def again(self) -> None:
        self.body()
        if self.unit.link:
            self.rejoin()
        self.json({})

    def rejoin(self) -> None:
        with self.unit.lock:
            p, self.unit.link = self.unit.link, None
        if p:
            p.terminate()
            p.wait()
        try:
            self.unit.join(5)
        except Trouble as e:
            self.unit.tell("off", str(e))

    GETS = [(r"/", page), (r"/((?:fonts/)?[\w-]+\.\w+)", file), (r"/api/everything", everything), (r"/api/code", code), (r"/api/names", names), (r"/api/snapshots", snapshots), (r"/api/presets", presets), (r"/api/module/([^/]+)", read_module), (r"/api/recordings/([^/]+)", recordings),
            (r"/api/recordings/([^/]+)/([^/]+)", recording), (r"/api/job/(\d+)", job_text), (r"/api/unit", from_unit), (r"/api/unit/log", unit_log)]
    POSTS = [(r"/api/job", job), (r"/api/job/stop", stop_job), (r"/api/connect", connect), (r"/api/disconnect", disconnect), (r"/api/giveback", give_back), (r"/api/unit", to_unit), (r"/api/unit/again", again)]
    PUTS = [(r"/api/code", write_code), (r"/api/names", keep_names), (r"/api/snapshots", keep_snapshots), (r"/api/presets/([^/]+)", write_presets), (r"/api/module/([^/]+)", write_module), (r"/api/recordings/([^/]+)/notes", keep_notes), (r"/api/recordings/([^/]+)/([^/]+)", keep_recording)]


def main() -> int:
    ap = argparse.ArgumentParser(description="Glint, for trying MAGPIE builds and shaping its sounds.")
    ap.add_argument("--port", type=int, default=8010)
    ap.add_argument("--pretend", action="store_true", help="use a pretend MPC Sample on this computer")
    ap.add_argument("--no-open", action="store_true", help="don't open the page")
    a = ap.parse_args()
    unit = Unit(a.pretend)
    Page.unit, Page.jobs, Page.key = unit, Jobs(unit), secrets.token_urlsafe(24)
    Page.hosts = {f"127.0.0.1:{a.port}", f"localhost:{a.port}"}
    try:
        server = ThreadingHTTPServer(("127.0.0.1", a.port), Page)
    except OSError:
        print(f"Port {a.port} is taken, maybe by another Glint. Try: make glint ARGS='--port {a.port + 1}'", file=sys.stderr)
        return 1
    server.daemon_threads = True
    at = f"http://127.0.0.1:{a.port}/"
    print(f"Glint is at {at}{'  (with a pretend MPC Sample)' if a.pretend else ''}\nControl and C stops it.")
    signal.signal(signal.SIGTERM, lambda *_: (_ for _ in ()).throw(KeyboardInterrupt()))
    if not a.no_open:
        threading.Timer(0.3, webbrowser.open, (at,)).start()
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nStopping.")
    finally:
        Page.jobs.stop()
        unit.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
