#!/usr/bin/env python3
# Offline fixture for the Key 61 and XL developer package installers.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

import gzip
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

SCRIPTS = Path(__file__).resolve().parents[1]
_spec = importlib.util.spec_from_file_location("mpc_project_qlinks", SCRIPTS / "mpc-project-qlinks.py")
project_qlinks = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(project_qlinks)
SSH_STUB = r"""
import os
from pathlib import Path
import subprocess
import sys

root = Path(os.environ["SSH_STUB_ROOT"])
host, command = sys.argv[-2:]
with (root / "ssh.log").open("a") as log:
    print(host, file=log)
routes = {
    "root@192.0.2.30": ("/sdcard/VST2 Plugins", "/var/tmp/filmstrips", "key61"),
    "root@192.0.2.126": ("/nvme/VST2 Plugins", "/var/volatile/tmp/filmstrips", "xl"),
}
plugin_root, cache, device = routes[host]
if not command.startswith("plugin_root="):   # scripts/device-test-project.sh: the device's projects live under /nvme (mapped into the fixture)
    mapped = str(root / device / "nvme")
    command = command.replace(mapped, "/nvme").replace("/nvme", mapped)   # the folder a first call printed is already mapped
    sys.exit(subprocess.run(["/bin/sh", "-c", command], stdin=sys.stdin).returncode)
assert command.startswith(f"plugin_root='{plugin_root}'; filmstrips='{cache}'; ")
command = command.replace(plugin_root, str(root / device / "VST2 Plugins"))
command = command.replace(cache, str(root / device / "filmstrips"))
command = command.replace("/tmp/synthyboy-overlay-", str(root / device / "synthyboy-overlay-"))
stubs = '''
systemctl() {
    [ "$#" = 2 ] && [ "$2" = acvs ] || return 1
    printf '%s\n' "$1" >> "$SSH_STUB_ROOT/service.log"
    if [ "$1" = start ] && [ "${FAIL_FIRST_START:-0}" = 1 ] &&
       [ ! -e "$SSH_STUB_ROOT/failed-once" ]; then
        touch "$SSH_STUB_ROOT/failed-once"
        return 1
    fi
}
sleep() {
    if [ "${CRASH_NEW:-0}" = 1 ] && [ "$1" = 5 ] && [ ! -e "$SSH_STUB_ROOT/crashed" ]; then
        touch "$SSH_STUB_ROOT/crashed"
        echo crash >> "$SSH_STUB_ROOT/service.log"
    fi
}
pidof() {
    [ -z "${NEVER_STOPS:-}" ] || { echo 1; return; }
    [ -f "$SSH_STUB_ROOT/service.log" ] || { echo 1; return; }
    [ "$(tail -n 1 "$SSH_STUB_ROOT/service.log")" = start ] || return 1
    grep -c . "$SSH_STUB_ROOT/service.log"
}
stat() {
    [ "$#" = 4 ] && [ "$1" = -f ] && [ "$2" = -c ] &&
        [ "$3" = '%b %a %c %d' ] && [ -d "$4" ] || return 2
    printf '100000 20000 10000 2000\n'
}
md5sum() { test -s "$1"; }
sha256sum() { shasum -a 256 "$@"; }
'''
archive = sys.stdin.buffer.read()
if os.environ.get("CORRUPT_SKIN"):
    archive = archive.replace(b"tile" + bytes(508), b"oops" + bytes(508), 1)
if os.environ.get("BROKEN_UPLOAD"):
    archive = b"truncated archive"
sys.exit(subprocess.run(["/bin/sh", "-c", stubs + command], input=archive).returncode)
"""


@unittest.skipIf(sys.platform == "win32", "the developer installers require a Unix shell")
class TestMpcDeveloperInstall(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.package = self.root / "source" / "Safian - VST - SynthyBoy"
        stub = self.root / "ssh"
        stub.write_text(f"#!{sys.executable}\n{SSH_STUB}", encoding="utf-8")
        stub.chmod(0o755)

    def write(self, root, name, contents):
        entry = root / name
        entry.parent.mkdir(parents=True, exist_ok=True)
        entry.write_bytes(contents)

    def run_installer(self, device, *args, **flags):
        # Run the validator with the same Python as the test and keep the SSH stub first.
        fixture_path = os.pathsep.join((str(self.root), str(Path(sys.executable).parent), os.defpath))
        env = dict(os.environ, PATH=fixture_path,
                   MPC_TOOLS=str(self.root / "mpc-tools"),
                   SSH_STUB_ROOT=str(self.root), MPC_K61_HOST="root@192.0.2.30", MPC_XL_HOST="root@192.0.2.126", **flags)
        # The local validator scans the full skin while other CTest targets generate artwork.
        return subprocess.run(
            [str(SCRIPTS / f"{device}-install.sh"), str(self.package), *args],
            env=env, capture_output=True, text=True, timeout=60,
        )

    def run_restore(self, device):
        package, self.package = self.package, "--restore"
        try:
            return self.run_installer(device)
        finally:
            self.package = package

    def target(self, device):
        return self.root / device / "VST2 Plugins" / "Safian - VST - SynthyBoy"

    def make_package(self, arch=None):
        files = {
            "Plugin Skins/corrupt_probe.bin": b"tile",   # (not a .png: the validator fails on a picture nothing names) the 4 bytes that CORRUPT_SKIN flips in the archive (the other skin files are the committed skin/)
            "plugin.json": (SCRIPTS.parent / "mpc-package" / "plugin.json").read_bytes(),   # the committed manifest: the package validator checks its format, kind and binary paths
            "version.xml": b"<version><uiversion>0.1.0.0</uiversion></version>",
        }
        if arch:
            files.update({
                f"VST/synthyboy-{arch}.so": b"binary",
                f"VST/synthyboy-overlay-gpu-{arch}": b"helper",
                "Presets/Factory preset.xpl": b"preset",
                "Content/presets/Factory preset.sbpreset": b"state",
                "Content/packs/bank/wavetable.wav": b"wavetable",
                "Content/packs/bank/samples/Kick.wav": b"sample",
                "Content/colors.json": (SCRIPTS.parent / "components" / "colors.json").read_bytes(),
                "Content/sizes.json": (SCRIPTS.parent / "components" / "sizes.json").read_bytes(),
            })
        for name, contents in files.items():
            self.write(self.package, name, contents)
            if name.startswith("VST/synthyboy-overlay-gpu-"):
                (self.package / name).chmod(0o755)   # install-mpc-package.sh requires the GPU helper to be executable (line 59)
        from mpc_skin_fixture import write_native_skin
        skins = self.package / "Plugin Skins"
        write_native_skin(skins)
        files.update({str(p.relative_to(self.package)): p.read_bytes()
                      for p in skins.rglob("*") if p.is_file()})   # the whole skin, browser_images/ included
        return files

    def assert_files(self, directory, files):
        for name, contents in files.items():
            self.assertEqual((directory / name).read_bytes(), contents, name)

    def events(self):
        return (self.root / "service.log").read_text().splitlines()

    def test_full_package_on_each_device(self):
        for device, remote_name, arch, other_arch, host in (
            ("k61", "key61", "arm32", "arm64", "root@192.0.2.30"),
            ("xl", "xl", "arm64", "arm32", "root@192.0.2.126"),
        ):
            with self.subTest(device=device):
                self.package = self.root / device / "source" / "Safian - VST - SynthyBoy"
                files = self.make_package(arch)
                target = self.target(remote_name)
                for folder in ("Plugin Skins", "Presets", "Content", "VST"):
                    self.write(target, f"{folder}/obsolete", b"stale")
                self.write(target, "local-note", b"keep")
                self.write(target, f"VST/synthyboy-{other_arch}.so", b"other arch")
                self.write(self.package, "Content/packs/bank/._wavetable.wav", b"AppleDouble")
                self.write(self.root / remote_name, "filmstrips/temp_123.img", b"cache")
                self.write(self.root / remote_name, "filmstrips/keep.img", b"keep")
                result = self.run_installer(device)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertIn("installed; app started", result.stdout)
                self.assert_files(target, files)
                self.assert_files(target, {
                    "local-note": b"keep", f"VST/synthyboy-{other_arch}.so": b"other arch",
                })
                for folder in ("Plugin Skins", "Presets", "Content", "VST"):
                    self.assertFalse((target / folder / "obsolete").exists())
                self.assertFalse((target / "Content/packs/bank/._wavetable.wav").exists())
                self.assertFalse((self.root / remote_name / "filmstrips/temp_123.img").exists())
                self.assertTrue((self.root / remote_name / "filmstrips/keep.img").exists())
                self.assertFalse((target.parent / ".synthyboy-install").exists())
                self.assertEqual((self.root / "ssh.log").read_text().splitlines()[-1], host)
        self.assertEqual(self.events(), ["stop", "start", "stop", "start"])

    def test_skin_only_package_keeps_omitted_folders(self):
        files = self.make_package()
        target = self.target("key61")
        installed = {
            "VST/synthyboy-arm32.so": b"current",
            "Presets/current.xpl": b"current preset",
            "Content/presets/current.sbpreset": b"current state",
        }
        for name, contents in installed.items():
            self.write(target, name, contents)
        result = self.run_installer("k61")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assert_files(target, {**files, **installed})
        self.assertEqual(self.events(), ["stop", "start"])

    def device_project(self, device, parameter_shift):
        """Put Sbtest.xpj on the fixture device: one track whose stored Q-Link map is the package skin's map, shifted by `parameter_shift` parameters."""
        qlinks = json.loads((self.package / "Plugin Skins/Q-Links.json").read_text(encoding="utf-8"))
        mapping = [{"parameterIndex": f"{t - 1} {s - 1} {q - 1}", "automationIndex": number + parameter_shift, "value": 0.5, "name": "p"}
                   for (t, s, q), number in sorted(project_qlinks.skin_map(qlinks).items())]
        document = {"data": {"tracks": [{"program": {"name": "Plugin 001", "customisable": {"mapping": mapping}}}]}}
        path = self.root / device / "nvme/MPC Documents/Projects/Sbtest.xpj"
        path.parent.mkdir(parents=True)
        path.write_bytes(gzip.compress(b"ACVS\n3.10.1.12\nSerialisableProjectData\njson\nLinux\n" + json.dumps(document).encode()))
        return path

    def test_stale_test_project_is_reset_by_the_install(self):
        self.make_package("arm32")
        project = self.device_project("key61", parameter_shift=1)
        result = self.run_installer("k61")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("test project reset", result.stdout, result.stderr)
        self.assertFalse(project.with_name("Sbtest.xpj.staged").exists())
        self.assertEqual(project_qlinks.track_maps(project_qlinks.load_project(project)), [])
        self.assertIn("installed; app started", result.stdout)

    def test_failed_install_leaves_the_stale_test_project_as_it_was(self):
        self.make_package("arm32")
        project = self.device_project("key61", parameter_shift=1)
        before = project.read_bytes()
        result = self.run_installer("k61", CORRUPT_SKIN="1")
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(project.read_bytes(), before)
        self.assertFalse(project.with_name("Sbtest.xpj.staged").exists())

    def test_fresh_test_project_is_left_untouched(self):
        self.make_package("arm64")
        project = self.device_project("xl", parameter_shift=0)
        before = project.read_bytes()
        result = self.run_installer("xl")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("agrees with the skin's Q-Link map", result.stderr)
        self.assertEqual(project.read_bytes(), before)

    def test_missing_test_project_is_a_note_and_the_install_continues(self):
        self.make_package("arm32")
        result = self.run_installer("k61")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("test project not reset", result.stderr)
        self.assertIn("installed; app started", result.stdout)

    def test_wrong_architecture_fails_before_ssh(self):
        self.make_package("arm64")
        result = self.run_installer("k61")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Missing VST/synthyboy-arm32.so", result.stderr)
        self.assertFalse((self.root / "ssh.log").exists())

    def test_missing_tui_fails_before_ssh(self):
        self.make_package("arm32")
        (self.package / "Plugin Skins/TUI.json").unlink()
        self.assertNotEqual(self.run_installer("k61").returncode, 0)
        self.assertFalse((self.root / "ssh.log").exists())

    def test_missing_theme_json_fails_before_ssh(self):
        self.make_package("arm32")
        (self.package / "Content/colors.json").unlink()
        result = self.run_installer("k61")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Content/colors.json", result.stderr)
        self.assertFalse((self.root / "ssh.log").exists())

    def test_corrupt_skin_transfer_leaves_installation_running(self):
        self.make_package("arm32")
        result = self.run_installer("k61", CORRUPT_SKIN="1")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("computed checksum did NOT match", result.stderr)
        self.assertFalse((self.root / "service.log").exists())

    def test_incomplete_transfer_leaves_installation_running(self):
        self.make_package("arm64")
        target = self.target("xl")
        self.write(target, "VST/synthyboy-arm64.so", b"current")
        result = self.run_installer("xl", BROKEN_UPLOAD="1")
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse((self.root / "service.log").exists())
        self.assert_files(target, {"VST/synthyboy-arm64.so": b"current"})
        self.assertFalse((target.parent / ".synthyboy-install").exists())

    def test_failed_restart_restores_previous_package(self):
        self.make_package("arm64")
        target = self.target("xl")
        installed = {"VST/synthyboy-arm64.so": b"current", "Presets/current.xpl": b"old"}
        for name, contents in installed.items():
            self.write(target, name, contents)
        result = self.run_installer("xl", FAIL_FIRST_START="1")
        self.assertNotEqual(result.returncode, 0)
        self.assertNotIn("installed; app started", result.stdout)
        self.assertEqual(self.events(), ["stop", "start", "stop", "start"])
        self.assert_files(target, installed)
        self.assertFalse((target / "Plugin Skins").exists())
        self.assertFalse((target.parent / ".synthyboy-install").exists())

    def kept(self, device):
        return self.root / device / ".synthyboy-previous"

    def test_replaced_installation_is_kept_and_restore_swaps_it_back(self):
        files = self.make_package("arm32")
        target = self.target("key61")
        old = {"VST/synthyboy-arm32.so": b"old binary", "Content/SynthyBoy/mine.wav": b"before"}
        for name, contents in old.items():
            self.write(target, name, contents)
        result = self.run_installer("k61")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assert_files(self.kept("key61"), old)
        self.write(target, "Content/SynthyBoy/mine.wav", b"added since")
        result = self.run_restore("k61")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("restored; app started", result.stdout)
        self.assert_files(target, {"VST/synthyboy-arm32.so": b"old binary", "Content/SynthyBoy/mine.wav": b"added since"})
        self.assert_files(self.kept("key61"), {"VST/synthyboy-arm32.so": files["VST/synthyboy-arm32.so"]})

    def test_restore_without_a_kept_installation_leaves_the_app_running(self):
        result = self.run_restore("xl")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("No kept installation", result.stderr)
        self.assertFalse((self.root / "service.log").exists())

    def test_app_that_does_not_stay_up_gets_the_previous_package_back(self):
        self.make_package("arm64")
        target = self.target("xl")
        self.write(target, "VST/synthyboy-arm64.so", b"current")
        result = self.run_installer("xl", CRASH_NEW="1")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("did not stay up", result.stderr)
        self.assertEqual(self.events(), ["stop", "start", "crash", "stop", "start"])
        self.assert_files(target, {"VST/synthyboy-arm64.so": b"current"})
        self.assertFalse(self.kept("xl").exists())

    def test_app_that_does_not_stop_changes_nothing(self):
        self.make_package("arm64")
        target = self.target("xl")
        self.write(target, "VST/synthyboy-arm64.so", b"current")
        result = self.run_installer("xl", NEVER_STOPS="1")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("did not stop", result.stderr)
        self.assert_files(target, {"VST/synthyboy-arm64.so": b"current"})


if __name__ == "__main__":
    unittest.main()
