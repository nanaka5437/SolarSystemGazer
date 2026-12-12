#!/usr/bin/env python3
"""Regenerate resources/fonts/NotoSansJP-subset.ttf.

Qt for WebAssembly only ships DejaVu, so every Japanese label in the UI would
render as tofu. Shipping the full variable Noto Sans JP would add ~9.6 MB to
the download, so the build embeds a static Regular instance subset to exactly
the characters the UI source files use (~550 glyphs, ~115 KB).

Run this after adding new Japanese strings to the UI:

    python -m pip install fonttools
    python tools/subset_font.py path/to/NotoSansJP.ttf

If the source font is a variable font (e.g. Noto Sans JP wght 100-900 from
Google Fonts), it is instanced at wght=400 first because its default instance
is Thin. Static TTF/OTF fonts are also supported directly.
"""

import glob
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "resources" / "fonts" / "NotoSansJP-subset.ttf"
SOURCES = ("*.cpp", "*.h", "qml/*.qml")


def used_characters() -> str:
    chars = set()
    for pattern in SOURCES:
        for path in glob.glob(str(ROOT / pattern)):
            chars.update(Path(path).read_text(encoding="utf-8"))
    # printable ASCII plus every non-ASCII character appearing in the sources
    keep = {chr(c) for c in range(0x20, 0x7F)} | {c for c in chars if ord(c) > 0x7F}
    keep.discard("\ufeff")
    return "".join(sorted(keep))


def main(source_font: str) -> int:
    src_path = Path(source_font)
    if not src_path.is_file():
        print(f"error: font file not found: {src_path}", file=sys.stderr)
        return 1

    from fontTools.ttLib import TTFont

    chars = used_characters()
    print(f"{len(chars)} characters kept")

    with tempfile.TemporaryDirectory() as tmpdir:
        tmp = Path(tmpdir)
        charfile = tmp / "chars.txt"
        charfile.write_text(chars, encoding="utf-8")

        with TTFont(src_path) as probe:
            is_variable = "fvar" in probe

        if is_variable:
            static_font = tmp / "regular.ttf"
            subprocess.run([sys.executable, "-m", "fontTools.varLib.instancer",
                            str(src_path), "wght=400", "-o", str(static_font)], check=True)
        else:
            static_font = src_path

        subset_tmp = tmp / "subset.ttf"
        subprocess.run([sys.executable, "-m", "fontTools.subset", str(static_font),
                        f"--text-file={charfile}", f"--output-file={subset_tmp}",
                        "--layout-features=", "--no-hinting",
                        "--name-IDs=0,1,2,3,4,5,6,13,14"], check=True)

        # instancing leaves the variable font's "Thin" name records behind
        patched_tmp = tmp / "patched.ttf"
        with TTFont(subset_tmp) as font:
            for nid, value in ((1, "Noto Sans JP"), (2, "Regular"),
                               (4, "Noto Sans JP Regular"), (6, "NotoSansJP-Regular")):
                font["name"].setName(value, nid, 3, 1, 0x409)
                font["name"].setName(value, nid, 1, 0, 0)
            font.save(patched_tmp)

        OUT.parent.mkdir(parents=True, exist_ok=True)
        staged = OUT.with_suffix(".ttf.tmp")
        shutil.copyfile(patched_tmp, staged)
        os.replace(staged, OUT)

    print(f"{OUT.relative_to(ROOT).as_posix()}: {OUT.stat().st_size / 1024:.0f} KiB")
    return 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print(__doc__, file=sys.stderr)
        sys.exit(2)
    sys.exit(main(sys.argv[1]))
