#!/usr/bin/env python3
"""Assemble the deployable site from a Qt wasm build, with hashed file names.

GitHub Pages serves everything with Cache-Control: max-age=600, so a browser
can keep using the previous SolarSystemGazer.js/.wasm for ten minutes after a
deploy. Putting the content hash in the file name makes every new build a new
URL, so only index.html (the entry point, which cannot be renamed) can be
served stale, and it always points at assets that match it.

    python3 wasm/make-dist.py <build-dir> <out-dir>
"""

import hashlib
import re
import sys
from pathlib import Path

APP = "SolarSystemGazer"


def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()[:8]


def main(build_dir: str, out_dir: str) -> int:
    build = Path(build_dir)
    out = Path(out_dir)

    missing = [f for f in (f"{APP}.js", f"{APP}.wasm", "qtloader.js", "index.html")
               if not (build / f).is_file()]
    if missing:
        print(f"error: missing build output: {', '.join(missing)}", file=sys.stderr)
        return 1

    if out.exists() and not out.is_dir():
        print(f"error: output path is not a directory: {out}", file=sys.stderr)
        return 1
    out.mkdir(parents=True, exist_ok=True)

    # remove only stale artefacts this script generated earlier; never touch
    # anything else in out_dir (it may be a user-chosen, non-empty directory)
    stale = re.compile(rf"^(?:{re.escape(APP)}\.[0-9a-f]{{8}}\.(?:wasm|js)"
                       rf"|qtloader\.[0-9a-f]{{8}}\.js|index\.html)$")
    for f in out.iterdir():
        if f.is_file() and stale.match(f.name):
            f.unlink()

    # ── wasm ───────────────────────────────────────────────────────────────
    wasm = (build / f"{APP}.wasm").read_bytes()
    wasm_name = f"{APP}.{digest(wasm)}.wasm"
    (out / wasm_name).write_bytes(wasm)

    # ── emscripten glue: it loads the wasm by name, so patch before hashing ─
    js = (build / f"{APP}.js").read_text(encoding="utf-8")
    wasm_pattern = re.compile(rf'(["\']){re.escape(APP)}\.wasm\1')
    js, wasm_count = wasm_pattern.subn(rf"\1{wasm_name}\1", js)
    if wasm_count == 0:
        print(f"error: {APP}.js does not reference {APP}.wasm as expected",
              file=sys.stderr)
        return 1
    js_bytes = js.encode("utf-8")
    js_name = f"{APP}.{digest(js_bytes)}.js"
    (out / js_name).write_bytes(js_bytes)

    # ── Qt loader ──────────────────────────────────────────────────────────
    loader = (build / "qtloader.js").read_bytes()
    loader_name = f"qtloader.{digest(loader)}.js"
    (out / loader_name).write_bytes(loader)

    # ── page shell ─────────────────────────────────────────────────────────
    html = (build / "index.html").read_text(encoding="utf-8")
    js_tag_pat = re.compile(rf'(src=["\']){re.escape(APP)}\.js(["\'])')
    loader_tag_pat = re.compile(r'(src=["\'])qtloader\.js(["\'])')
    html, js_tag_count = js_tag_pat.subn(rf"\1{js_name}\2", html)
    html, loader_tag_count = loader_tag_pat.subn(rf"\1{loader_name}\2", html)
    if js_tag_count == 0 or loader_tag_count == 0:
        print("error: index.html did not contain expected script tags",
              file=sys.stderr)
        return 1
    (out / "index.html").write_bytes(html.encode("utf-8"))

    for f in sorted(out.iterdir()):
        if f.is_file():
            print(f"{f.stat().st_size / 1024:10.1f} KiB  {f.name}")
    return 0


if __name__ == "__main__":
    if len(sys.argv) != 3:
        print(__doc__, file=sys.stderr)
        sys.exit(2)
    sys.exit(main(sys.argv[1], sys.argv[2]))
