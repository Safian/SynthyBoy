#!/usr/bin/env python3
# SynthyBoy - localhost browser view of the MPC Key 61 display.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Show the Key 61 display in a local browser using read-only SSH captures."""

import argparse
from contextlib import contextmanager
import gzip
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import io
import json
from pathlib import Path
import runpy
import shlex
import shutil
import signal
import subprocess
from threading import Condition, Event, Thread
import time

ROOT = Path(__file__).resolve().parents[1]
CAPTURE = ROOT / "tools/mpc-device/screen-capture.sh"
SCREEN = ROOT / ".agents/skills/mpc-open-screen/mpc-screen.py"
DISPLAY_PLANES = {"k61": (33, 38), "xl": (34, 46)}  # primary, SynthyBoy overlay
MAX_FRAME = 16 * 1024 * 1024
# The options of every device connection (scripts/device-env.sh --ssh-options), and a dead link ends the stream.
SSH_OPTIONS = (["ssh", "-T"] + subprocess.check_output(["bash", str(ROOT / "scripts/device-env.sh"), "--ssh-options"], text=True).split()
               + ["-o", "ServerAliveInterval=3", "-o", "ServerAliveCountMax=2"])
PAGE = b"""<!doctype html>
<html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>MPC Key 61 Live Screen</title>
<link rel="icon" href="data:,">
<style>
  :root { color-scheme: dark; font: 14px system-ui, sans-serif; background: #101113; }
  body { margin: 0; min-height: 100dvh; display: grid; grid-template-rows: auto 1fr; }
  header { display: flex; justify-content: space-between; gap: 12px; align-items: center;
           padding: 12px 20px; border-bottom: 1px solid #303236; }
  output { color: #b9bdc3; }
  main { display: grid; place-items: center; padding: 12px; min-height: 0; }
  img { display: block; width: 100%; max-height: calc(100dvh - 74px); object-fit: contain; }
</style>
<header><strong>MPC Key 61</strong><output id="state">Waiting for the screen</output></header>
<main><img id="screen" src="/stream.mjpg" alt="MPC Key 61 live screen"></main>
<script>
const screen = document.querySelector('#screen');
const state = document.querySelector('#state');
screen.onerror = () => setTimeout(() => { screen.src = '/stream.mjpg?' + Date.now(); }, 1200);
async function update() {
  try {
    const { message, brightness } = await (await fetch('/status', { cache: 'no-store' })).json();
    state.textContent = message + (brightness === null ? '' : ' / Backlight ' + brightness);
  } catch {
    state.textContent = 'Viewer disconnected';
  }
  setTimeout(update, 1000);
}
update();
</script>
</html>
"""


class Frames:
    def __init__(self):
        self.condition = Condition()
        self.stopped = Event()
        self.listeners = 0
        self.sequence = 0
        self.frame = None
        self.captured_at = None
        self.overlay_revision = None
        self.message = "Waiting for the screen"
        self.process = None

    @contextmanager
    def subscribe(self):
        with self.condition:
            self.listeners += 1
            previous = self.sequence
            self.condition.notify_all()
        try:
            yield previous
        finally:
            with self.condition:
                self.listeners -= 1
                self.condition.notify_all()

    def next(self, previous, timeout, *, timed=False):
        with self.condition:
            self.condition.wait_for(
                lambda: self.sequence != previous or self.stopped.is_set(), timeout
            )
            if self.sequence != previous and not self.stopped.is_set():
                picture = (self.captured_at, self.frame, self.overlay_revision) if timed else self.frame
                return self.sequence, picture
            return previous, None

    def stop(self):
        self.stopped.set()
        with self.condition:
            if self.process is not None and self.process.poll() is None:
                self.process.terminate()
            self.condition.notify_all()


def read_frame(source, compression, decompress=None):
    header = source.readline(120)
    if not header.endswith(b"\n"):
        raise EOFError("Capture connection closed")
    try:
        size, host_size, overlay_fb, brightness, *timestamp = map(int, header.split())
        if len(timestamp) > 1:
            raise ValueError("Invalid capture timestamp")
    except ValueError as exc:
        raise ValueError("Invalid capture header") from exc
    if size == 0:
        return None
    if not 0 < size <= MAX_FRAME or not 0 <= host_size <= MAX_FRAME:
        raise ValueError("Invalid capture length")
    compressed = source.read(size)
    if len(compressed) != size:
        raise EOFError("Incomplete capture")
    if decompress is not None:
        raw = decompress(compressed)
    elif compression == "zstd":
        raw = subprocess.run(["zstd", "-qdc"], input=compressed, capture_output=True,
                             check=True, timeout=5).stdout
    else:
        raw = gzip.decompress(compressed)
    if not host_size <= len(raw) <= MAX_FRAME:
        raise ValueError("Invalid decompressed frame length")
    return host_size, raw, overlay_fb, brightness, timestamp[0] / 1e9 if timestamp else None


def capture(frames, host, compose, rotation, fps, *, planes=DISPLAY_PLANES["k61"], stream=None, decompress=None):
    while not frames.stopped.is_set():
        with frames.condition:
            frames.condition.wait_for(lambda: frames.listeners or frames.stopped.is_set())
            if frames.stopped.is_set():
                return
            frames.message = "Connecting to MPC"
        try:
            if stream is None:
                probe = subprocess.run(
                    SSH_OPTIONS + [host, "test -x /tmp/drmgrab && test -x /tmp/pgrab"
                                   " && { command -v zstd || echo gzip; }"],
                    text=True, capture_output=True, timeout=10,
                )
                if probe.returncode:
                    raise RuntimeError("Cannot reach the MPC capture helpers over SSH")
                compression = "zstd" if shutil.which("zstd") and probe.stdout.strip().endswith("/zstd") else "gzip"
                command = shlex.join(["sh", "-c", CAPTURE.read_text(), "capture", compression, *map(str, planes)])
            else:
                compression = "zstd"
                command = shlex.join(stream)
            with subprocess.Popen(SSH_OPTIONS + [host, command],
                                  stdin=subprocess.PIPE, stdout=subprocess.PIPE) as process:
                try:
                    with frames.condition:
                        frames.process = process
                    previous_host = previous_overlay = b""
                    jpeg = None
                    overlay_revision = frames.sequence
                    while not frames.stopped.is_set():
                        with frames.condition:
                            if not frames.listeners:
                                frames.message = "Waiting for a viewer"
                                break
                        start = time.monotonic()
                        if stream is None:
                            process.stdin.write(b"\n")
                            process.stdin.flush()
                        captured = read_frame(process.stdout, compression, decompress)
                        if captured is not None:
                            host_size, raw, overlay_fb, brightness, source_time = captured
                            if host_size:
                                previous_host = raw[:host_size]
                            if not previous_host:
                                raise ValueError("Missing host frame")
                            overlay = raw[host_size:]
                            overlay_changed = overlay != previous_overlay
                            if jpeg is None or host_size or overlay_changed:
                                image, note = compose(previous_host, overlay, rotation)
                                jpeg = None
                                if not overlay_fb or note.startswith("overlay composed"):
                                    buffer = io.BytesIO()
                                    image.save(buffer, format="JPEG", quality=86)
                                    jpeg = buffer.getvalue()
                            previous_overlay = overlay
                            overlay_revision += overlay_changed
                            if jpeg is not None:
                                with frames.condition:
                                    frames.frame = (jpeg, overlay_fb, brightness)
                                    frames.captured_at = source_time if source_time is not None else start
                                    frames.overlay_revision = overlay_revision if overlay_fb else None
                                    frames.sequence += 1
                                    frames.message = "Live"
                                    frames.condition.notify_all()
                        if stream is None:
                            frames.stopped.wait(max(0, 1 / fps - (time.monotonic() - start)))
                finally:
                    with frames.condition:
                        frames.process = None
                    if process.poll() is None and stream is not None:
                        process.terminate()
                    elif process.poll() is None:
                        try:
                            process.stdin.close()
                            process.wait(timeout=2)
                        except (OSError, subprocess.TimeoutExpired):
                            process.terminate()
        except (EOFError, OSError, RuntimeError, ValueError, subprocess.SubprocessError) as exc:
            with frames.condition:
                frames.message = f"Capture unavailable · {exc}"
            frames.stopped.wait(1)


def handler_for(frames):
    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def send_bytes(self, status, content_type, data):
            self.send_response(status)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(data)

        def do_GET(self):
            self.connection.settimeout(8)
            path = self.path.partition("?")[0]
            try:
                self.serve(path)
            except (BrokenPipeError, ConnectionResetError, TimeoutError):
                pass

        def serve(self, path):
            if path == "/":
                self.send_bytes(200, "text/html; charset=utf-8", PAGE)
            elif path == "/status":
                with frames.condition:
                    data = json.dumps({
                        "message": frames.message,
                        "sequence": frames.sequence,
                        "overlay_fb": frames.frame[1] if frames.frame else None,
                        "brightness": frames.frame[2] if frames.frame else None,
                    })
                self.send_bytes(200, "application/json", data.encode())
            elif path == "/frame.jpg":
                with frames.subscribe() as previous:
                    _, frame = frames.next(previous, 7)
                    if frame is None:
                        self.send_bytes(503, "text/plain", b"No live frame\n")
                    else:
                        self.send_bytes(200, "image/jpeg", frame[0])
            elif path == "/stream.mjpg":
                self.send_response(200)
                self.send_header("Content-Type", "multipart/x-mixed-replace; boundary=frame")
                self.send_header("Cache-Control", "no-store")
                self.end_headers()
                with frames.subscribe() as previous:
                    while True:
                        previous, frame = frames.next(previous, 8)
                        if frame is None:
                            break
                        jpeg, overlay, brightness = frame
                        self.wfile.write(
                            f"--frame\r\nContent-Type: image/jpeg\r\nContent-Length: {len(jpeg)}\r\n"
                            f"X-Overlay-Fb: {overlay}\r\nX-Backlight: {brightness}\r\n\r\n".encode()
                        )
                        self.wfile.write(jpeg + b"\r\n")
            else:
                self.send_error(404)

    return Handler


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--fps", type=int, choices=range(1, 21), default=12, metavar="1..20")
    args = parser.parse_args()
    screen = runpy.run_path(str(SCREEN))
    profile = screen["PROFILES"]["k61"]
    host = screen["Device"](profile)._host()
    frames = Frames()
    with ThreadingHTTPServer(("127.0.0.1", args.port), handler_for(frames)) as server:
        worker = Thread(target=capture, args=(frames, host, screen["compose"],
                                             profile["rotation"], args.fps), daemon=True)
        worker.start()
        print(f"MPC Key 61 Live Screen: http://127.0.0.1:{server.server_port}/", flush=True)
        signal.signal(signal.SIGTERM, signal.default_int_handler)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass
        finally:
            frames.stop()
            worker.join(timeout=10)


if __name__ == "__main__":
    main()
