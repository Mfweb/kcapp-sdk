# Copyright (c) 2026 Mfweb
# SPDX-License-Identifier: MIT

"""Build all three test guests and verify their ABI against fixed byte layouts."""
import argparse
import sys
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
SDK = HERE.parents[1]


def run(*args, cwd=None):
    subprocess.run(args, cwd=cwd, check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--zig", help="Use zig cc in place of clang and wasm-ld")
    parser.add_argument("--tinygo", default="tinygo")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        out = Path(temp)
        c = [args.zig, "cc", "-target", "wasm32-freestanding"] if args.zig else [
            "clang", "--target=wasm32-unknown-unknown"]
        run(*c, "-Oz", "-nostdlib", "-Wl,--no-entry", "-I", SDK / "c", HERE / "client.c",
            "-o", out / "c.wasm")
        rust = ["rustc", "--edition=2024", "--target", "wasm32-unknown-unknown",
                "-C", "target-cpu=mvp", "-C", "panic=abort", "-C", "opt-level=s"]
        lib = out / "libkcapp.rlib"
        run(*rust, "--crate-name", "kcapp", "--crate-type=rlib", SDK / "rust/src/lib.rs", "-o", lib)
        run(*rust, "--crate-type=cdylib", "--extern", f"kcapp={lib}", HERE / "client.rs",
            "-o", out / "rust.wasm")
        run(sys.executable, SDK / "go/build_app.py", "--tinygo", args.tinygo, "-o", out / "go.wasm",
            ".", cwd=HERE / "go")
        run("node", HERE / "check.mjs", out / "c.wasm", out / "go.wasm", out / "rust.wasm")
