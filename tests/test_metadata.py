# Copyright (c) 2026 Mfweb
# SPDX-License-Identifier: MIT

"""Exercise the public metadata CLI without a target device or SDK toolchain."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

SDK = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(SDK))
from app_name import HEADER, metadata, sections


class MetadataTests(unittest.TestCase):
    def test_optional_cli(self):
        with tempfile.TemporaryDirectory() as temp:
            guest = Path(temp) / "guest.kcapp"
            output = Path(temp) / "out.kcapp"
            # An unrelated custom section must survive editing byte for byte.
            original = HEADER + b"\0\x06\x03fooOK"
            guest.write_bytes(original)

            def edit(*args):
                subprocess.run(
                    [sys.executable, SDK / "app_name.py", guest, *args], check=True
                )

            edit()
            self.assertEqual(guest.read_bytes(), original)
            edit("Display", "--version", "1.2", "--author", "川")
            first = guest.read_bytes()
            self.assertEqual(
                first, metadata(original, title="Display", version="1.2", author="川")
            )
            edit("--author", "", "-o", output)
            self.assertEqual(guest.read_bytes(), first)
            self.assertEqual(
                [t for t, _ in sections(output.read_bytes())],
                [b"kcapp.title", b"kcapp.version", b"foo"],
            )
            edit("--name", "Renamed")
            self.assertIn(b"Renamed", guest.read_bytes())
            edit("--name", "", "--version", "", "--author", "")
            self.assertEqual(guest.read_bytes(), original)
            edit("--type", "demod", "--demod-category", "broadcast")
            self.assertEqual(
                [t for t, _ in sections(guest.read_bytes())],
                [b"kcapp.type", b"kcapp.demod.category", b"foo"],
            )
            edit("--type", "app")
            self.assertEqual(
                [t for t, _ in sections(guest.read_bytes())], [b"kcapp.type", b"foo"]
            )
            edit("--type", "")
            self.assertEqual(guest.read_bytes(), original)

    def test_invalid_values(self):
        for key, value in (
            ("title", "x" * 96),
            ("author", "川" * 22),
            ("version", "v" * 32),
            ("author", "line\nbreak"),
            ("version", "\u202eabc"),
            ("app_type", "tx"),
            ("demod_category", "unknown"),
        ):
            with self.assertRaises(ValueError):
                metadata(HEADER, **{key: value})


if __name__ == "__main__":
    unittest.main()
