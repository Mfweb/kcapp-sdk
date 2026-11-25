# Copyright (c) 2026 Mfweb
# SPDX-License-Identifier: MIT

"""Write optional KC908 app metadata stored in Wasm custom sections."""
import argparse
import os
from pathlib import Path
import tempfile

from go.build_app import leb, number

HEADER = b"\0asm\1\0\0\0"
LIMITS = {"title": 95, "author": 63, "version": 31}


def sections(module):
    if module[:8] != HEADER or len(module) > 4 << 20:
        raise ValueError("expected a Wasm v1 application of at most 4 MiB")
    pos = 8
    while pos < len(module):
        start = pos
        kind = module[pos]
        length, pos = number(module, pos + 1)
        end = pos + length
        if end > len(module):
            raise ValueError("truncated Wasm section")
        tag = None
        if kind == 0:
            length, addr = number(module, pos)
            if addr + length > end:
                raise ValueError("invalid custom section name")
            tag = module[addr:addr + length]
        yield tag, module[start:end]
        pos = end


def metadata(module, *, title=None, author=None, version=None):
    updates = set()
    out = bytearray(HEADER)
    for key, value in (("title", title), ("author", author), ("version", version)):
        if value is None:
            continue
        data = value.encode("utf-8")
        if len(data) > LIMITS[key] or value != value.strip(" ") or any(
            ord(c) < 32 or 127 <= ord(c) <= 159 or 0x2028 <= ord(c) <= 0x202e
            or 0x2066 <= ord(c) <= 0x2069 for c in value
        ):
            raise ValueError(f"{key} must be at most {LIMITS[key]} UTF-8 bytes without controls or outer spaces")
        tag = ("kcapp." + key).encode("ascii")
        updates.add(tag)
        if data:
            payload = leb(len(tag)) + tag + data
            out += b"\0" + leb(len(payload)) + payload
    for tag, raw in sections(module):
        if tag not in updates:
            out += raw
    if len(out) > 4 << 20:
        raise ValueError("application exceeds 4 MiB")
    return bytes(out)


def named(module, title):
    return metadata(module, title=title)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("module", type=Path)
    parser.add_argument("title", nargs="?", help="display name (also available as --name)")
    parser.add_argument("--name", help="display name")
    parser.add_argument("--author")
    parser.add_argument("--version", help="app version as display text")
    parser.add_argument("-o", type=Path, help="output file (default: edit in place)")
    args = parser.parse_args()
    if args.title is not None and args.name is not None:
        parser.error("specify the name once")
    source = args.module.read_bytes()
    try:
        data = metadata(source, title=args.name if args.name is not None else args.title,
                        author=args.author, version=args.version)
    except ValueError as exc:
        parser.error(str(exc))
    output = args.o or args.module
    if output == args.module and data == source:
        return
    with tempfile.NamedTemporaryFile(dir=output.parent, delete=False) as temp:
        temp.write(data)
    try:
        os.replace(temp.name, output)
    finally:
        Path(temp.name).unlink(missing_ok=True)


if __name__ == "__main__":
    main()
