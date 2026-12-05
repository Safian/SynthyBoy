# SynthyBoy - Unit and integration tests for gen-mpc-xpl.py
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

import json
import os
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

# Add scripts directory to module path
REPO_ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))
from factory_presets import FACTORY_PRESET_COUNT  # noqa: E402
SCRIPTS_DIR = REPO_ROOT / "scripts"
if str(SCRIPTS_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPTS_DIR))

import importlib.util

spec = importlib.util.spec_from_file_location("gen_mpc_xpl", SCRIPTS_DIR / "gen-mpc-xpl.py")
gen_mpc_xpl = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gen_mpc_xpl)

FIXTURES_DIR = Path(__file__).resolve().parent / "fixtures"
DEC_PY = FIXTURES_DIR / "dec_juce_state.py"

# The one file the device wrote that these tests rely on: what the MPC XL's own "save plugin preset" produced (the same file test_gen_xpl_presets.py checks).
# It is the reference for the format the host writes; every chunk the other tests feed to the generator is made here (make_chunk).
OBSERVED = Path(__file__).resolve().parent / "data" / "synthyboy-host-saved-Space-Wobble-Bass.xpl"
OBSERVED_NAME = "Space Wobble Bass *"
OBSERVED_PROGRAMS = 113      # the program count of the MPC's list when it saved OBSERVED
OBSERVED_CHUNK_SIZE = 50193  # its chunk payload (50353 decoded bytes minus the 160 byte bank header)


def make_chunk(name: str, program: int = 1) -> bytes:
    """A chunk of the plugin's JSON form made by the test: what the generator needs of it is the program name and the bytes."""
    return json.dumps({"mpcProgram": program, "mpcProgramName": name, "params": {"osc1.level": 0.5, "filter1.cutoff": 0.25}}, separators=(",", ":")).encode("utf-8")


def observed_template():
    return gen_mpc_xpl.parse_xpl(OBSERVED.read_text(encoding="utf-8"))


class TestJuceBase64(unittest.TestCase):
    """Test JUCE custom base64 encoder and decoder."""

    def test_roundtrip_random_and_edge_cases(self):
        lengths = list(range(0, 33)) + [48, 63, 64, 65, 100, 255, 256, 1024, 65536]
        for length in lengths:
            data = os.urandom(length)
            encoded = gen_mpc_xpl.encode_juce_base64(data)
            decoded = gen_mpc_xpl.decode_juce_base64(encoded)
            self.assertEqual(decoded, data, f"Mismatch at length {length}")

        # Edge patterns: all 0s, all 0xFF, alternating
        for pattern in [b"\x00" * 50, b"\xff" * 50, bytes([i % 256 for i in range(256)])]:
            encoded = gen_mpc_xpl.encode_juce_base64(pattern)
            decoded = gen_mpc_xpl.decode_juce_base64(encoded)
            self.assertEqual(decoded, pattern)

    def test_error_handling(self):
        with self.assertRaises(ValueError):
            gen_mpc_xpl.decode_juce_base64("no_dot_here")
        with self.assertRaises(ValueError):
            gen_mpc_xpl.decode_juce_base64("notanumber.ABCD")
        with self.assertRaises(ValueError):
            gen_mpc_xpl.decode_juce_base64("4.AB$D")  # '$' not in alphabet

    def test_host_saved_example_decode_reencode(self):
        content = OBSERVED.read_text(encoding="utf-8")
        m = re.search(r"<state>(.*?)</state>", content, re.S)
        self.assertIsNotNone(m, "Missing <state> in the host-saved file")
        orig_state_str = m.group(1).strip()

        decoded_bytes = gen_mpc_xpl.decode_juce_base64(orig_state_str)
        re_encoded_str = gen_mpc_xpl.encode_juce_base64(decoded_bytes)
        self.assertEqual(re_encoded_str, orig_state_str, "Decode -> re-encode did not produce identical string")


class TestBankHeader(unittest.TestCase):
    """Test VST2 160-byte fxBank header parsing and reconstruction."""

    def test_header_fields_named_and_explained(self):
        hdr = observed_template()["header"]

        self.assertEqual(hdr["chunk_magic"], b"CcnK", "chunkMagic must be 'CcnK'")
        self.assertEqual(hdr["byte_size"], 0, "byteSize is 0 in host-saved files")
        self.assertEqual(hdr["fx_magic"], b"FBCh", "fxMagic must be 'FBCh' (FxBankChunk)")
        self.assertEqual(hdr["version"], 1, "format version must be 1")
        self.assertEqual(hdr["fx_id"], b"SfSB", "fxID must be 'SfSB'")
        self.assertEqual(hdr["fx_version"], 1000, "fxVersion must be 1000")
        self.assertEqual(hdr["num_programs"], OBSERVED_PROGRAMS, "numPrograms is the one of the host-saved file")
        self.assertEqual(hdr["current_program"], 0, "currentProgram is 0")
        self.assertEqual(hdr["future"], b"\x00" * 124, "future padding must be 124 zero bytes")
        self.assertEqual(hdr["chunk_size"], OBSERVED_CHUNK_SIZE, "chunkSize must match chunk length")

    def test_header_rebuilt_from_chunk_size(self):
        parsed = observed_template()
        orig_header_bytes = parsed["state_bytes"][:160]

        # Rebuild header only knowing chunk payload length
        rebuilt_header = gen_mpc_xpl.build_bank_header(
            chunk_size=len(parsed["chunk_bytes"]),
            num_programs=parsed["header"]["num_programs"],
            fx_id=parsed["header"]["fx_id"],
            fx_version=parsed["header"]["fx_version"],
        )
        self.assertEqual(rebuilt_header, orig_header_bytes, "Rebuilt bank header does not match original byte-for-byte")

    def test_header_of_a_generated_file_parses_back(self):
        chunk = make_chunk("Test Bass")
        header = gen_mpc_xpl.build_bank_header(chunk_size=len(chunk), num_programs=7, current_program=3)
        self.assertEqual(len(header), 160)
        parsed = gen_mpc_xpl.parse_bank_header(header)
        self.assertEqual((parsed["chunk_magic"], parsed["fx_magic"], parsed["fx_id"]), (b"CcnK", b"FBCh", b"SfSB"))
        self.assertEqual((parsed["num_programs"], parsed["current_program"], parsed["chunk_size"], parsed["byte_size"]), (7, 3, len(chunk), 0))
        self.assertEqual(parsed["future"], b"\x00" * 124)


class TestXplEnvelope(unittest.TestCase):
    """Test .xpl XML envelope parsing and byte-for-byte formatting."""

    def test_envelope_byte_for_byte_reproduction(self):
        orig_bytes = OBSERVED.read_bytes()

        parsed = gen_mpc_xpl.parse_xpl(orig_bytes.decode("utf-8"))
        rendered_text = gen_mpc_xpl.render_xpl(
            version_file=parsed["version_file"],
            version_date=parsed["version_date"],
            plugin_attrs=parsed["plugin_attrs"],
            preset=parsed["preset"],
            state_b64=parsed["state_b64"],
        )
        self.assertEqual(rendered_text.encode("utf-8"), orig_bytes, "Rendered .xpl XML does not match the host-saved file byte-for-byte")


class TestFilenameRules(unittest.TestCase):
    """Test FAT/exFAT filename safety and collision handling."""

    def test_sanitize_filename(self):
        self.assertEqual(gen_mpc_xpl.sanitize_filename("Acid Saw Reso"), "Acid Saw Reso.xpl")
        self.assertEqual(gen_mpc_xpl.sanitize_filename("Lead <1>: Saw/Square?"), "Lead -1- Saw-Square.xpl")
        self.assertEqual(gen_mpc_xpl.sanitize_filename("Bass | Test *"), "Bass - Test.xpl")
        self.assertEqual(gen_mpc_xpl.sanitize_filename("Pad . . "), "Pad.xpl")
        self.assertEqual(gen_mpc_xpl.sanitize_filename("..."), "Preset.xpl")
        self.assertEqual(gen_mpc_xpl.sanitize_filename("Test\x00\x1fName"), "Test-Name.xpl")

    def test_collision_detection(self):
        with tempfile.TemporaryDirectory() as tmp_dir:
            tmp_path = Path(tmp_dir)
            chunks_dir = tmp_path / "chunks"
            chunks_dir.mkdir()
            out_dir = tmp_path / "out"

            # Create two colliding chunks (e.g. 'Lead:1' and 'Lead/1' both sanitize to 'Lead-1.xpl')
            (chunks_dir / "prog_001.chunk").write_bytes(make_chunk("Lead:1", 1))
            (chunks_dir / "prog_002.chunk").write_bytes(make_chunk("Lead/1", 2))

            cmd = [
                sys.executable,
                str(SCRIPTS_DIR / "gen-mpc-xpl.py"),
                "--chunks",
                str(chunks_dir),
                "--template",
                str(OBSERVED),
                "--out",
                str(out_dir),
            ]
            res = subprocess.run(cmd, capture_output=True, text=True)
            self.assertNotEqual(res.returncode, 0, "Colliding preset names must cause error exit")
            self.assertIn("collision", res.stderr.lower())


class TestGeneratedFileComparison(unittest.TestCase):
    """Test generated preset file comparison against the host-saved example."""

    def test_generated_file_diff_against_host_saved(self):
        tmpl_info = observed_template()
        orig_bytes = OBSERVED.read_bytes()
        chunk_data = tmpl_info["chunk_bytes"]

        # 1. Exact reproduction: using identical template parameters, identical chunk
        fname, xml_text = gen_mpc_xpl.create_xpl_from_chunk(
            chunk_bytes=chunk_data,
            preset_name=tmpl_info["preset"],
            template_info=tmpl_info,
            num_programs=tmpl_info["header"]["num_programs"],
        )
        self.assertEqual(fname, "Space Wobble Bass.xpl")
        self.assertEqual(
            xml_text.encode("utf-8"),
            orig_bytes,
            "Generated file with template's exact parameters must be 100% byte-for-byte identical",
        )

        # 2. Overridden plugin-path: exactly and ONLY the 'file' attribute bytes differ
        custom_plugin_path = "/media/custom/VST/synthyboy-arm32.so"
        _, xml_custom_path = gen_mpc_xpl.create_xpl_from_chunk(
            chunk_bytes=chunk_data,
            preset_name=tmpl_info["preset"],
            template_info=tmpl_info,
            plugin_path=custom_plugin_path,
            num_programs=tmpl_info["header"]["num_programs"],
        )
        # Parse both and verify only plugin_attrs['file'] differs
        parsed_custom = gen_mpc_xpl.parse_xpl(xml_custom_path)
        self.assertEqual(parsed_custom["plugin_attrs"]["file"], custom_plugin_path)
        self.assertEqual(parsed_custom["preset"], tmpl_info["preset"])
        self.assertEqual(parsed_custom["version_file"], tmpl_info["version_file"])
        self.assertEqual(parsed_custom["version_date"], tmpl_info["version_date"])
        self.assertEqual(parsed_custom["state_bytes"], tmpl_info["state_bytes"])
        for k in tmpl_info["plugin_attrs"]:
            if k != "file":
                self.assertEqual(parsed_custom["plugin_attrs"][k], tmpl_info["plugin_attrs"][k])

        # 3. Overridden date: exactly and ONLY the 'date' attribute bytes differ
        custom_date = "2030-01-02-12-00"
        _, xml_custom_date = gen_mpc_xpl.create_xpl_from_chunk(
            chunk_bytes=chunk_data,
            preset_name=tmpl_info["preset"],
            template_info=tmpl_info,
            date_override=custom_date,
            num_programs=tmpl_info["header"]["num_programs"],
        )
        parsed_date = gen_mpc_xpl.parse_xpl(xml_custom_date)
        self.assertEqual(parsed_date["version_date"], custom_date)
        self.assertEqual(parsed_date["plugin_attrs"], tmpl_info["plugin_attrs"])
        self.assertEqual(parsed_date["state_bytes"], tmpl_info["state_bytes"])


class TestPresetGenerationWithHelperOrMadeChunks(unittest.TestCase):
    """Test preset generation with the native helper when it is built, or with chunks made by the test."""

    def test_cli_check_command(self):
        cmd = [sys.executable, str(SCRIPTS_DIR / "gen-mpc-xpl.py"), "--check", str(OBSERVED)]
        res = subprocess.run(cmd, capture_output=True, text=True)
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertIn("Check: OK", res.stdout)
        self.assertIn("Preset Name: " + OBSERVED_NAME, res.stdout)
        self.assertIn("numPrograms:    %d" % OBSERVED_PROGRAMS, res.stdout)

    def test_all_factory_presets_with_helper_or_made_chunks(self):
        # Look for built native helper and plugin module
        build_dirs = [REPO_ROOT / "build-native", *sorted(REPO_ROOT.glob("build-native-*")), REPO_ROOT / "build-mpc", REPO_ROOT / "build"]   # build-native-<arch>: scripts/build-mpc.sh
        helper_bin = None
        plugin_bin = None
        for b in build_dirs:
            h = b / "shell-mpc" / "dump_mpc_chunks"
            if not h.is_file():
                h = b / "dump_mpc_chunks"
            if h.is_file() and os.access(h, os.X_OK):
                helper_bin = h
            for ext in [".dylib", ".so"]:
                p = b / "shell-mpc" / f"synthyboy_mpc{ext}"
                if p.is_file():
                    plugin_bin = p
                    break
            if helper_bin and plugin_bin:
                break

        with tempfile.TemporaryDirectory() as tmp_dir:
            tmp_path = Path(tmp_dir)
            chunks_dir = tmp_path / "chunks"
            chunks_dir.mkdir()
            out_dir = tmp_path / "xpl_out"

            if helper_bin and plugin_bin:
                print(f"[test] Running native helper {helper_bin} with {plugin_bin}")
                h_cmd = [str(helper_bin), str(plugin_bin), str(REPO_ROOT / "content" / "presets"), str(chunks_dir)]
                h_res = subprocess.run(h_cmd, capture_output=True, text=True)
                self.assertEqual(h_res.returncode, 0, f"Helper failed: {h_res.stderr}\n{h_res.stdout}")

                # Run gen-mpc-xpl.py
                gen_cmd = [
                    sys.executable,
                    str(SCRIPTS_DIR / "gen-mpc-xpl.py"),
                    "--chunks",
                    str(chunks_dir),
                    "--template",
                    str(OBSERVED),
                    "--plugin-path",
                    "/sdcard/VST2 Plugins/Safian - VST - SynthyBoy/VST/synthyboy-arm32.so",
                    "--out",
                    str(out_dir),
                ]
                gen_res = subprocess.run(gen_cmd, capture_output=True, text=True)
                self.assertEqual(gen_res.returncode, 0, f"Generator failed: {gen_res.stderr}\n{gen_res.stdout}")

                # Verify one .xpl file per factory preset (the .sbpreset files of content/presets)
                xpl_files = list(out_dir.glob("*.xpl"))
                self.assertEqual(len(xpl_files), FACTORY_PRESET_COUNT, f"Expected {FACTORY_PRESET_COUNT} preset files, got {len(xpl_files)}")

                # Check each file has valid envelope and header, and decodes (dec.py) to the structure of the file the device wrote
                device_structure = TestDecodesLikeDeviceFiles._structure(TestDecodesLikeDeviceFiles._decode_with_dec_py(OBSERVED))
                for xf in xpl_files:
                    header, keys, param_keys = TestDecodesLikeDeviceFiles._structure(TestDecodesLikeDeviceFiles._decode_with_dec_py(xf))
                    # The file the device wrote has the chunk members of its build; this build's chunk has gained members since, which it writes between the old ones.
                    # What must hold: the same bank header, and every chunk member of the device's file is still there, in the same order (the parameter text is sparse: only keys that differ from the default are written).
                    def in_order(old_keys, new_keys):
                        it = iter(new_keys)
                        return all(k in it for k in old_keys)
                    self.assertEqual(header, device_structure[0], f"{xf.name}: bank header differs from the device's file")
                    self.assertTrue(in_order(device_structure[1], keys), f"{xf.name}: a chunk member of the device's file is missing or moved")
                    self.assertIn("mpcOutputLimiter", keys, f"{xf.name}: no limiter setting in the chunk")
                    parsed = gen_mpc_xpl.parse_xpl(xf.read_text(encoding="utf-8"))
                    self.assertEqual(parsed["header"]["num_programs"], FACTORY_PRESET_COUNT + 1)   # the factory presets and Init
                    self.assertEqual(parsed["header"]["chunk_magic"], b"CcnK")
                    self.assertEqual(parsed["header"]["fx_magic"], b"FBCh")
                    self.assertGreater(len(parsed["chunk_bytes"]), 1000)
            else:
                # No build: the generator works from chunks made here
                print("[test] Native helper not built; verifying with chunks made by the test")
                made = {"Test Bass": 1, "Test Harp": 2}
                for name, program in made.items():
                    (chunks_dir / f"prog_{program:03d}.chunk").write_bytes(make_chunk(name, program))
                gen_cmd = [
                    sys.executable,
                    str(SCRIPTS_DIR / "gen-mpc-xpl.py"),
                    "--chunks",
                    str(chunks_dir),
                    "--template",
                    str(OBSERVED),
                    "--out",
                    str(out_dir),
                ]
                gen_res = subprocess.run(gen_cmd, capture_output=True, text=True)
                self.assertEqual(gen_res.returncode, 0, f"Generator failed: {gen_res.stderr}\n{gen_res.stdout}")
                xpl_files = list(out_dir.glob("*.xpl"))
                self.assertEqual(len(xpl_files), len(made))
                for name in made:
                    self.assertTrue((out_dir / f"{name}.xpl").is_file())
                parsed = gen_mpc_xpl.parse_xpl((out_dir / "Test Bass.xpl").read_text(encoding="utf-8"))
                self.assertEqual(parsed["header"]["num_programs"], len(made) + 1)   # the chunks of the set and Init
                self.assertEqual(parsed["chunk_bytes"], make_chunk("Test Bass", 1))

    def test_create_xpl_derives_factory_programs_by_default(self):
        tmpl = observed_template()
        self.assertEqual(tmpl["header"]["num_programs"], OBSERVED_PROGRAMS)  # the template is a host-saved file with its own count
        # Without num_programs override, it derives the factory preset count + 1 (Init)
        _, xml_text = gen_mpc_xpl.create_xpl_from_chunk(make_chunk("Test Bass"), "Test Bass", tmpl)
        parsed = gen_mpc_xpl.parse_xpl(xml_text)
        self.assertEqual(parsed["header"]["num_programs"], FACTORY_PRESET_COUNT + 1)   # the factory presets and Init

    def test_create_xpl_override_num_programs(self):
        _, xml_text = gen_mpc_xpl.create_xpl_from_chunk(make_chunk("Test Bass"), "Test Bass", observed_template(), num_programs=150)
        parsed = gen_mpc_xpl.parse_xpl(xml_text)
        self.assertEqual(parsed["header"]["num_programs"], 150)

    def test_cli_num_programs_override(self):
        for number in (150, 137):
            with tempfile.TemporaryDirectory() as tmp:
                chunks_dir = Path(tmp) / "chunks"
                chunks_dir.mkdir()
                out_dir = Path(tmp) / "out"
                (chunks_dir / "prog_001.chunk").write_bytes(make_chunk("Test Bass"))
                cmd = [
                    sys.executable,
                    str(SCRIPTS_DIR / "gen-mpc-xpl.py"),
                    "--chunks", str(chunks_dir),
                    "--template", str(OBSERVED),
                    "--out", str(out_dir),
                    "--num-programs", str(number),
                ]
                res = subprocess.run(cmd, capture_output=True, text=True)
                self.assertEqual(res.returncode, 0, f"Generator failed: {res.stderr}\n{res.stdout}")
                gen_file = out_dir / "Test Bass.xpl"
                self.assertTrue(gen_file.is_file())
                parsed = gen_mpc_xpl.parse_xpl(gen_file.read_text(encoding="utf-8"))
                self.assertEqual(parsed["header"]["num_programs"], number)


class TestDecodesLikeDeviceFiles(unittest.TestCase):
    """A generated file must decode with the investigation's decoder (dec.py) to the same structure as a file the device wrote."""

    @staticmethod
    def _decode_with_dec_py(xpl_path: Path) -> bytes:
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "state.bin"
            res = subprocess.run([sys.executable, "-I", str(DEC_PY), str(xpl_path), str(out)], capture_output=True, text=True)
            assert res.returncode == 0, res.stderr
            line = res.stdout.splitlines()[0].split()
            assert line[0] == line[1], f"dec.py: declared length {line[0]} != decoded {line[1]}"
            return out.read_bytes()

    @staticmethod
    def _structure(blob: bytes):
        """What must be the same: the 160 byte bank header (except chunkSize and numPrograms), the order of the keys of the JSON chunk and the set of the parameter keys."""
        header = blob[:24] + blob[28:156]
        chunk_size = int.from_bytes(blob[156:160], "big")
        assert chunk_size == len(blob) - 160
        doc = json.loads(blob[160:].decode("utf-8"))
        return header, list(doc.keys()), list(doc["params"].keys())

    def test_generated_files_decode_to_the_structure_of_the_device_files(self):
        device_blob = self._decode_with_dec_py(OBSERVED)
        tmpl = observed_template()
        chunk = tmpl["chunk_bytes"]
        for name in (tmpl["preset"], "Another Name"):
            _, xml_text = gen_mpc_xpl.create_xpl_from_chunk(chunk, name, tmpl, num_programs=tmpl["header"]["num_programs"])
            with tempfile.TemporaryDirectory() as tmp:
                generated = Path(tmp) / "generated.xpl"
                generated.write_bytes(xml_text.encode("utf-8"))
                gen_blob = self._decode_with_dec_py(generated)
                self.assertEqual(self._structure(gen_blob), self._structure(device_blob), f"{name}: structure differs from the device's file")
                self.assertEqual(gen_blob, device_blob, f"{name}: the decoded state differs from the one the device wrote")
                # the envelope: the lines of the template (date, plugin attributes, file times are the device's) but the preset name and the state
                gen_lines = generated.read_bytes().decode("utf-8").split("\r\n")
                tmpl_lines = OBSERVED.read_bytes().decode("utf-8").split("\r\n")
                self.assertEqual(len(gen_lines), len(tmpl_lines))
                differing = [i for i, (a, b) in enumerate(zip(gen_lines, tmpl_lines)) if a != b]
                self.assertEqual([i for i in differing if not tmpl_lines[i].lstrip().startswith(("<preset>", "<state>"))], [], "envelope lines differ from the template")
                self.assertTrue(all(gen_lines[i].lstrip().startswith(("<preset>", "<state>")) for i in differing))

    def test_a_made_chunk_decodes_to_itself(self):
        tmpl = observed_template()
        chunk = make_chunk("Test Bass", 4)
        _, xml_text = gen_mpc_xpl.create_xpl_from_chunk(chunk, "Test Bass", tmpl, num_programs=9)
        with tempfile.TemporaryDirectory() as tmp:
            generated = Path(tmp) / "generated.xpl"
            generated.write_bytes(xml_text.encode("utf-8"))
            blob = self._decode_with_dec_py(generated)
        self.assertEqual(blob[160:], chunk)
        device_blob = self._decode_with_dec_py(OBSERVED)
        self.assertEqual(blob[:24] + blob[28:156], device_blob[:24] + device_blob[28:156])
        self.assertEqual(self._structure(blob)[1], ["mpcProgram", "mpcProgramName", "params"])

    def test_preset_names_are_xml_escaped(self):
        tmpl = observed_template()
        _, xml_text = gen_mpc_xpl.create_xpl_from_chunk(tmpl["chunk_bytes"], "Rock & <Roll> \"Bass\" 'n'", tmpl)
        import xml.etree.ElementTree as ET
        root = ET.fromstring(xml_text.encode("utf-8"))
        self.assertEqual(root.find("preset").text, "Rock & <Roll> \"Bass\" 'n'", "a name with markup characters must survive as text")
        parsed = gen_mpc_xpl.parse_xpl(xml_text)
        self.assertEqual(parsed["preset"], "Rock & <Roll> \"Bass\" 'n'", "parse_xpl gives the name back unescaped")

    def test_generated_file_is_well_formed_xml_with_the_device_root(self):
        import xml.etree.ElementTree as ET
        tmpl = observed_template()
        _, xml_text = gen_mpc_xpl.create_xpl_from_chunk(make_chunk("Test Bass"), "Test Bass", tmpl)
        for data in (OBSERVED.read_bytes(), xml_text.encode("utf-8")):
            root = ET.fromstring(data)
            self.assertEqual(root.tag, "pluginstate")
            self.assertEqual([c.tag for c in root], ["version", "PLUGIN", "preset", "state"])


if __name__ == "__main__":
    unittest.main()
