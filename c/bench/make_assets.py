# Copyright (c) 2026 Mfweb
# SPDX-License-Identifier: MIT

"""Generate small deterministic media for the gate-closed signal-source test."""
from pathlib import Path
import argparse
import struct
import wave

def create(target):
    target.mkdir(parents=True, exist_ok=True)
    for name, channels, width in (("iq", 2, 4), ("voice", 1, 2)):
        with wave.open(str(target / f"kc-bench-{name}.wav"), "wb") as out:
            out.setparams((channels, width, 32000, 0, "NONE", ""))
            out.writeframes(bytes(3200 * channels * width))
    width, height = 32, 24
    data = b"".join(bytes((x*7, y*10, 96)) for y in range(height) for x in range(width))
    header = struct.pack("<2sIHHI", b"BM", len(data)+54, 0, 0, 54)
    header += struct.pack("<IiiHHIIiiII", 40, width, height, 1, 24, 0, len(data), 0, 0, 0, 0)
    (target / "kc-bench-sstv.bmp").write_bytes(header + data)

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    create(parser.parse_args().directory)
