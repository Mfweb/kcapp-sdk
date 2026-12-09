# Copyright (c) 2026 Mfweb
# SPDX-License-Identifier: MIT

"""Package the external SDK and its built example applications."""
import argparse
import hashlib
from pathlib import Path
import zipfile

from app_name import HEADER, sections

SDK = Path(__file__).resolve().parent
FILES = (
    "LICENSE",
    "README.md",
    "README.zh-CN.md",
    "BENCHMARKS.md",
    "app_name.py",
    "package_sdk.py",
    "c/bench/report.h",
    "c/bench/compute.c",
    "c/bench/display.c",
    "c/bench/receive.c",
    "c/bench/media.c",
    "c/bench/make_assets.py",
    "c/bench/sound.c",
    "c/bench/source.c",
    "c/kcapp.h",
    "c/kcapp_client.h",
    "c/kcapp_lvgl.h",
    "c/examples/hello.c",
    "c/examples/receiver.c",
    "c/examples/modem_rx.c",
    "c/examples/modes.c",
    "c/examples/shift_exit.c",
    "c/apps/kcapp_gfx.h",
    "c/apps/sat_math.h",
    "c/apps/sat_tracker.c",
    "c/apps/ism_decode.h",
    "c/apps/ism_analyzer.c",
    "c/apps/audio_dsp.h",
    "c/apps/audio_scope.c",
    "c/apps/nfm_dsp.h",
    "c/apps/ham_memory.c",
    "go/go.mod",
    "go/kcapp.go",
    "go/build_app.py",
    "go/examples/display/main.go",
    "rust/Cargo.toml",
    "rust/Cargo.lock",
    "rust/src/lib.rs",
    "rust/examples/decoders.rs",
    "rust/examples/hello.rs",
    "tests/test_metadata.py",
    "tests/test_apps_dsp.c",
    "tests/abi/run.py",
    "tests/abi/check.mjs",
    "tests/abi/client.c",
    "tests/abi/client.rs",
    "tests/abi/go/go.mod",
    "tests/abi/go/main.go",
)
EXAMPLES = (
    "00-C-Hello.kcapp",
    "01-C-Receiver.kcapp",
    "02-Go-Display.kcapp",
    "03-Rust-Decoders.kcapp",
    "04-C-Shift-Exit.kcapp",
    "05-C-Modes.kcapp",
    "Bench-media.kcapp",
    "Bench-compute.kcapp",
    "Bench-display.kcapp",
    "Bench-receive.kcapp",
    "Bench-sound.kcapp",
    "Bench-source.kcapp",
)


def package(apps, output):
    files = {name: (SDK / name).read_bytes() for name in FILES}
    public_sections = {
        b"kcapp.title",
        b"kcapp.author",
        b"kcapp.version",
        b"kcapp.type",
        b"kcapp.demod.category",
        b"target_features",
    }
    for name in EXAMPLES:
        module = (apps / name).read_bytes()
        # Ship runnable examples and app metadata. Compiler debug/name sections
        # can embed build-machine paths even in an otherwise portable module.
        files["apps/" + name] = HEADER + b"".join(
            raw
            for tag, raw in sections(module)
            if tag is None or tag in public_sections
        )
    for name in ("kc-bench-iq.wav", "kc-bench-voice.wav", "kc-bench-sstv.bmp"):
        files["apps/assets/" + name] = (apps / "assets" / name).read_bytes()
    files["SHA256SUMS"] = "".join(
        f"{hashlib.sha256(data).hexdigest()}  {name}\n"
        for name, data in sorted(files.items())
    ).encode()
    with zipfile.ZipFile(output, "w") as archive:
        for name, data in sorted(files.items()):
            entry = zipfile.ZipInfo(name)
            entry.compress_type = zipfile.ZIP_DEFLATED
            archive.writestr(entry, data)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("apps", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    package(args.apps, args.output)
