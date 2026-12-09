#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "$0")/.."
archive=${1:?Usage: bash windows/package.sh OUTPUT.zip [BUILD_DIR] [--local-xhup]}
build=${2:-windows/build}
toolchain_docs=${MINGW_DOC_ROOT:-/usr/share}
python3 - "$archive" "$build" "$toolchain_docs" "${3:-}" <<'PY'
import sys
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

output, build, share = map(Path, sys.argv[1:4])
variant = sys.argv[4]
if variant not in ("", "--local-xhup"):
    sys.exit(f"Unknown package option: {variant}")
local_xhup = variant == "--local-xhup"
files = {
    "README.md": Path("README.md"),
    "WINDOWS.md": Path("WINDOWS.md"),
    "THIRD_PARTY_NOTICES.md": Path("THIRD_PARTY_NOTICES.md"),
    "data/README.md": Path("data/README.md"),
    "data/flypy.tsv": Path("prototype/flypy.tsv" if local_xhup else "data/default-flypy.tsv"),
    "windows/build/ZijingIME.dll": build / "ZijingIME.dll",
    "windows/build/ZijingTableEditor.exe": build / "ZijingTableEditor.exe",
    "licenses/GCC-MinGW-w64.txt": share / "doc/gcc-mingw-w64-base/copyright",
    "licenses/MinGW-w64.txt": share / "doc/mingw-w64-common/copyright",
}
if not local_xhup:
    for name in ("CC0-1.0.txt", "yi-bai-ids.txt", "mozillazg-pinyin-data.txt"):
        files[f"licenses/{name}"] = Path("data/licenses") / name
for name in ("GPL-2", "GPL-3", "LGPL-2", "LGPL-2.1"):
    files[f"licenses/{name}.txt"] = share / f"common-licenses/{name}"
for path in files.values():
    if not path.is_file():
        sys.exit(f"Missing package input: {path}")

output.parent.mkdir(parents=True, exist_ok=True)
with ZipFile(output, "w", ZIP_DEFLATED) as package:
    for name, path in files.items():
        package.write(path, name)
    for name in ("register.cmd", "unregister.cmd", "update.cmd", "update.ps1"):
        path = Path("windows") / name
        package.writestr(str(path), path.read_bytes().replace(b"\r\n", b"\n").replace(b"\n", b"\r\n"))
PY
