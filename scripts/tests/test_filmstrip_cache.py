# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Exercise the actual remote install transaction with simulated MPC cache pressure."""
import hashlib
import io
import os
from pathlib import Path
import subprocess
import tarfile
import tempfile
import unittest

INSTALLER = Path(__file__).resolve().parents[1] / "install-mpc-package.sh"


@unittest.skipUnless(os.name == "posix", "requires a POSIX shell")
class FilmstripCacheTest(unittest.TestCase):
    def test_installer_parses_with_the_local_bash(self):
        subprocess.run(["bash", "-n", str(INSTALLER)], check=True)

    def install(self, root, pressure, after):
        cache = root / "filmstrips"
        cache.mkdir()
        (cache / "temp_1.img").write_bytes(b"cache")
        (cache / "keep.img").write_bytes(b"keep")
        (cache / "temp_link.img").symlink_to(cache / "keep.img")
        target = root / "plugins" / "Safian - VST - SynthyBoy"
        (target / "VST").mkdir(parents=True)
        (target / "VST/synthyboy-arm64.so").write_bytes(b"old")
        archive = io.BytesIO()
        data = b"new"
        manifest = hashlib.sha256(data).hexdigest().encode() + b"  VST/synthyboy-arm64.so\n"
        with tarfile.open(fileobj=archive, mode="w") as tar:
            for name, content in (("VST/synthyboy-arm64.so", data), ("package.sha256", manifest)):
                entry = tarfile.TarInfo(name)
                entry.size = len(content)
                tar.addfile(entry, io.BytesIO(content))
        remote = INSTALLER.read_text().split("<<'REMOTE'\n", 1)[1].split("\nREMOTE\n", 1)[0]
        remote = remote.replace("/tmp/synthyboy-overlay-", str(root / "overlay-"))
        stubs = r'''
systemctl() { printf '%s\n' "$1" >> "$events"; }
sleep() { :; }
pidof() {
    [ -f "$events" ] || { echo 1; return; }
    [ "$(tail -n 1 "$events")" = start ] || return 1
    grep -c . "$events"
}
df() { echo "unexpected df call" >&2; return 2; }
stat() {
    [ "$#" = 4 ] && [ "$1" = -f ] && [ "$2" = -c ] &&
        [ "$3" = '%b %a %c %d' ] && [ "$4" = "$filmstrips" ] || return 2
    values=$pressure
    [ -f "$filmstrips/temp_1.img" ] || values=$after
    printf '100000 %s 10000 %s\n' "${values%:*}" "${values#*:}"
}
'''
        env = dict(os.environ, plugin_root=str(target.parent), filmstrips=str(cache),
                   arch="arm64", other_arch="arm32", pressure=pressure, after=after,
                   events=str(root / "events"))
        result = subprocess.run(["sh", "-c", stubs + remote], input=archive.getvalue(),
                                capture_output=True, env=env, timeout=20)
        self.assertEqual((root / "events").read_text().splitlines(), ["stop", "start"])
        self.assertFalse((cache / "temp_1.img").exists())
        self.assertTrue((cache / "temp_link.img").is_symlink())
        self.assertEqual((cache / "keep.img").read_bytes(), b"keep")
        self.assertFalse((target.parent / ".synthyboy-install").exists())
        return result, (target / "VST/synthyboy-arm64.so").read_bytes()

    def test_full_cache_recovers_before_install(self):
        with tempfile.TemporaryDirectory() as tmp:
            result, binary = self.install(Path(tmp), "0:0", "5000:100")
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(binary, b"new")
            self.assertIn(b"Low filmstrip cache headroom", result.stderr)

    def test_pressure_remaining_on_either_resource_preserves_old_install(self):
        for after in ("4999:100", "5000:99", "unknown:100"):
            with self.subTest(after=after), tempfile.TemporaryDirectory() as tmp:
                result, binary = self.install(Path(tmp), "0:0", after)
                self.assertNotEqual(result.returncode, 0)
                self.assertEqual(binary, b"old")
                self.assertIn(b"insufficient or unverifiable headroom", result.stderr)


if __name__ == "__main__":
    unittest.main()
