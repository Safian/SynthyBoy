#!/usr/bin/env python3
# SynthyBoy - MP4 recording of the MPC host and SynthyBoy overlay.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Record the composed MPC screen and report its observed source frame rate."""

import argparse
from ctypes import CDLL, c_int, c_size_t, c_void_p, create_string_buffer
from ctypes.util import find_library
from hashlib import sha256
import os
from pathlib import Path
import runpy
import shutil
import signal
import subprocess
import tempfile
from threading import Thread
import time

from screen_capture import DEVICES, directory_lock

ROOT = Path(__file__).resolve().parents[1]
LIVE_SCREEN = ROOT / "scripts/k61-live-screen.py"
VIDEO_FPS = 30


def record(frames, output, duration):
    if output.exists():
        raise ValueError(f"{output} already exists")
    with tempfile.TemporaryDirectory(prefix=".mpc-record-", dir=output.parent) as temp:
        target = Path(temp) / "screen.mp4"
        command = ["ffmpeg", "-hide_banner", "-loglevel", "error", "-f", "image2pipe",
                   "-framerate", str(VIDEO_FPS), "-c:v", "mjpeg", "-i", "-", "-an",
                   "-c:v", "libx264", "-preset", "veryfast", "-pix_fmt", "yuv420p",
                   "-movflags", "+faststart", str(target)]
        with frames.subscribe() as sequence, subprocess.Popen(command, stdin=subprocess.PIPE) as encoder:
            try:
                sequence, sample = frames.next(sequence, 12, timed=True)
                if sample is None:
                    raise ValueError(f"No usable screen frame. {frames.message}")
                start, _, _ = sample
                end = start + duration
                receive_deadline = time.monotonic() + duration + 2
                captured = changing = overlay_frames = overlay_changes = written = dropped = 0
                last_jpeg = last_overlay = None
                last_capture = start
                longest_gap = 0.0
                print("Recording MPC screen…", flush=True)
                while sample is not None and sample[0] < end:
                    captured_at, (jpeg, _, _), overlay = sample
                    longest_gap = max(longest_gap, captured_at - last_capture)
                    last_capture = captured_at
                    frame_index = round((captured_at - start) * VIDEO_FPS)
                    while written < frame_index:
                        encoder.stdin.write(last_jpeg)
                        written += 1
                    captured += 1
                    changing += jpeg != last_jpeg
                    overlay_frames += overlay is not None
                    overlay_changes += overlay is not None and overlay != last_overlay
                    last_jpeg, last_overlay = jpeg, overlay
                    next_sequence, sample = frames.next(sequence, max(0, receive_deadline - time.monotonic()), timed=True)
                    if sample is not None and sample[0] < end:
                        dropped += next_sequence - sequence - 1
                    sequence = next_sequence
                while written < round(duration * VIDEO_FPS):
                    encoder.stdin.write(last_jpeg)
                    written += 1
                encoder.stdin.close()
                if encoder.wait(timeout=45):
                    raise ValueError("FFmpeg could not finish the MP4")
                if not overlay_frames:
                    raise ValueError("No SynthyBoy overlay was captured. Open a SynthyBoy page with a live graph.")
                # Link atomically without overwriting an existing recording.
                os.link(target, output)
                longest_gap = max(longest_gap, end - last_capture)
                print(f"{captured} captured frames in {duration:g} s ({captured / duration:.2f} fps); "
                      f"{changing} changed screen frames; {overlay_frames} frames with the overlay "
                      f"({overlay_changes} distinct successive overlay frames); {dropped} skipped by recorder; "
                      f"{written} video frames at {VIDEO_FPS} fps; longest source gap "
                      f"{longest_gap * 1000:.1f} ms.", flush=True)
            finally:
                if encoder.poll() is None:
                    encoder.terminate()


def zstd_decoder(max_frame):
    library = find_library("zstd")
    executable = shutil.which("zstd")
    if library is None and executable:
        library_path = Path(executable).resolve().parent.parent / "lib/libzstd.dylib"
        if library_path.is_file():
            library = str(library_path)
    if library is None:
        if not executable:
            raise ValueError("Install Zstandard on this computer to use the streaming recorder")
        return None

    zstd = CDLL(library)
    zstd.ZSTD_decompress.argtypes = [c_void_p, c_size_t, c_void_p, c_size_t]
    zstd.ZSTD_decompress.restype = c_size_t
    zstd.ZSTD_isError.argtypes = [c_size_t]
    zstd.ZSTD_isError.restype = c_int
    buffer = create_string_buffer(max_frame)

    def decode(data):
        size = zstd.ZSTD_decompress(buffer, max_frame, data, len(data))
        if zstd.ZSTD_isError(size):
            raise ValueError("Invalid Zstandard capture")
        return buffer[:size]

    return decode


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--device", choices=DEVICES, default="xl")
    parser.add_argument("--seconds", type=float, default=8)
    parser.add_argument("--fps", type=int, choices=range(1, 61), metavar="1..60",
                        help="target source captures per second (36 with a streaming helper, 30 otherwise)")
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    if not 0.1 <= args.seconds <= 300:
        parser.error("--seconds must be between 0.1 and 300")
    if args.output.suffix.lower() != ".mp4" or not args.output.parent.is_dir():
        parser.error("output must be an .mp4 path in an existing directory")
    if shutil.which("ffmpeg") is None:
        parser.error("FFmpeg is required")
    live = runpy.run_path(str(LIVE_SCREEN))
    screen = runpy.run_path(str(live["SCREEN"]))
    profile = screen["PROFILES"][args.device]
    device = screen["Device"](profile)
    planes = live["DISPLAY_PLANES"][args.device]
    device_name, architecture, _, lock = DEVICES[args.device]
    try:
        with directory_lock(Path(screen["TOOLS"]) / lock):
            kwargs = {"planes": planes}
            helper_path = f"{architecture}/screen-stream"
            helper = Path(screen["TOOLS"]) / helper_path
            native_stream = helper.is_file()
            source_fps = args.fps or (36 if native_stream else VIDEO_FPS)
            if native_stream:
                kwargs["decompress"] = zstd_decoder(live["MAX_FRAME"])
                digest = sha256(helper.read_bytes()).hexdigest()[:16]
                remote = "/tmp/sb-screen-stream-" + digest
                if not device._ensure_tool(remote, helper_path):
                    raise ValueError(f"Unable to prepare the {device_name} capture helper")
                kwargs["stream"] = [remote, "auto", *map(str, planes), str(source_fps)]
            else:
                print(f"Using request-driven capture. Build the streaming helper with "
                      f"tools/mpc-device/build.sh --recorder-only --device {args.device}.", flush=True)
                for helper in ("drmgrab", "pgrab"):
                    if not device._ensure_tool("/tmp/" + helper, profile[helper]):
                        raise ValueError(f"Unable to prepare MPC capture helper {helper}")
            frames = live["Frames"]()
            worker = Thread(target=live["capture"], args=(frames, device._host(), screen["compose"],
                            profile["rotation"], source_fps), kwargs=kwargs, daemon=True)
            worker.start()
            signal.signal(signal.SIGTERM, signal.default_int_handler)
            try:
                record(frames, args.output, args.seconds)
            finally:
                frames.stop()
                worker.join(timeout=10)
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
