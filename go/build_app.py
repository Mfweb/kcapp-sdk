# Copyright (c) 2026 Mfweb
# SPDX-License-Identifier: MIT

"""Build a normal Go main package for KC908 with TinyGo's freestanding target."""
import argparse
from pathlib import Path
import subprocess
import tempfile


def leb(n):
    result = bytearray()
    while n >= 128:
        result.append((n & 127) | 128)
        n >>= 7
    result.append(n)
    return result


def number(data, cursor):
    value = 0
    for shift in range(0, 35, 7):
        if cursor >= len(data):
            raise ValueError("truncated Wasm u32")
        byte = data[cursor]
        if shift == 28 and byte > 15:
            raise ValueError("invalid Wasm u32")
        cursor += 1
        value |= (byte & 127) << shift
        if byte < 128:
            return value, cursor
    raise ValueError("invalid Wasm u32")


def app_entry(module):
    # Preserve TinyGo's command entry, which initializes the heap and runs
    # package init functions before main. Change only its public export name.
    if module[:8] != b'\0asm\1\0\0\0':
        raise ValueError("expected Wasm v1")
    out = bytearray(module[:8])
    cursor = 8
    renamed = False
    while cursor < len(module):
        kind = module[cursor]
        size, start = number(module, cursor + 1)
        data = module[start:start + size]
        if len(data) != size:
            raise ValueError("truncated Wasm section")
        cursor = start + size
        if kind == 7:
            count, pos = number(data, 0)
            exports = leb(count)
            for _ in range(count):
                n, pos = number(data, pos)
                name = data[pos:pos + n]
                pos += n
                export_kind = data[pos]
                index, pos = number(data, pos + 1)
                if name == b"kc_main":
                    raise ValueError("Go programs should define main, not export kc_main")
                if name == b"_start" and export_kind == 0:
                    name = b"kc_main"
                    renamed = True
                exports.extend(leb(len(name)) + name + bytes([export_kind]) + leb(index))
            data = exports
        out.extend(bytes([kind]) + leb(len(data)) + data)
    if not renamed:
        raise ValueError("TinyGo command entry missing")
    return out


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("-o", type=Path, required=True)
    parser.add_argument("--tinygo", default="tinygo")
    parser.add_argument("package", nargs="?", default=".")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        wasm = Path(temp) / "app.wasm"
        subprocess.run([args.tinygo, "build", "-target=wasm-unknown", "-buildmode=default",
                        "-panic=trap", "-no-debug", "-o", str(wasm), args.package], check=True)
        args.o.write_bytes(app_entry(wasm.read_bytes()))
