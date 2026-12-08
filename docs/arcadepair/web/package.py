#!/usr/bin/env python3
"""Embed a MAME WebAssembly build and its JavaScript loader in one HTML file."""

import argparse
import base64
import gzip
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("template", type=Path)
    parser.add_argument("javascript", type=Path)
    parser.add_argument("wasm", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    template = args.template.read_bytes()
    javascript = base64.b64encode(args.javascript.read_bytes())
    wasm = args.wasm.read_bytes()
    if not wasm.startswith(b"\0asm"):
        parser.error(f"{args.wasm} is not a WebAssembly binary")
    compressed_wasm = base64.b64encode(gzip.compress(wasm, mtime=0))
    page = template.replace(b"@MAME_JS@", javascript).replace(b"@MAME_WASM@", compressed_wasm)
    args.output.write_bytes(page)


if __name__ == "__main__":
    main()
