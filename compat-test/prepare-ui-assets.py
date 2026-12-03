"""Populate llama.cpp-omni's UI dist from its checked-in prebuilt chat page."""

from __future__ import annotations

import gzip
import shutil
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
OMNI = ROOT / "llama.cpp-omni"
PUBLIC = OMNI / "tools" / "server" / "public"
DIST = OMNI / "tools" / "ui" / "dist"


def main() -> None:
    index_gz = PUBLIC / "index.html.gz"
    loading = PUBLIC / "loading.html"
    if not index_gz.is_file() or not loading.is_file():
        raise FileNotFoundError("checked-in Omni UI assets are missing")

    DIST.mkdir(parents=True, exist_ok=True)
    (DIST / "index.html").write_bytes(gzip.decompress(index_gz.read_bytes()))
    shutil.copyfile(loading, DIST / "loading.html")

    # The checked-in page is self-contained. The current UI asset embed target
    # still requires these two asset names, so provide valid minimal responses.
    (DIST / "bundle.js").write_text("/* page scripts are inline */", encoding="utf-8")
    (DIST / "bundle.css").write_text("/* page styles are inline */", encoding="utf-8")

    print("Prepared prebuilt UI assets:")
    for path in sorted(DIST.iterdir()):
        print(f"  {path.name}: {path.stat().st_size} bytes")


if __name__ == "__main__":
    main()
