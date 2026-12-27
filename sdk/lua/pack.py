#!/usr/bin/env python3
"""Makes the pack of a plugin: <name>.ivplugin.

    python3 pack.py PLUGIN_FOLDER [--out FOLDER]

The pack has plugin.toml and the files and assets that the manifest lists. It
has no other file. A file gets the run bit if it has that bit on disk, or if it
starts as a script or as a program of macOS or Linux. So a pack that Windows
made also runs on macOS. Needs Python 3.11 or later.
"""

import argparse
import os
import re
import sys
import tomllib
import zipfile
from pathlib import Path

NAME = re.compile(r"[a-z0-9-]+")
PART = re.compile(r"[A-Za-z0-9._-]+")
# The first bytes of a script, of an ELF program and of a Mach-O program.
PROGRAM_STARTS = (
    b"#!",
    b"\x7fELF",
    b"\xcf\xfa\xed\xfe",
    b"\xce\xfa\xed\xfe",
    b"\xca\xfe\xba\xbe",
)
UNIX = 3


class PackError(Exception):
    """Why no pack was made."""


def listed_paths(folder: Path) -> tuple[str, list[str]]:
    """The name of the plugin, and the paths of the pack."""
    manifest = folder / "plugin.toml"
    if not manifest.is_file():
        raise PackError(f"{folder} has no plugin.toml")
    try:
        table = tomllib.loads(manifest.read_text(encoding="utf-8"))
    except tomllib.TOMLDecodeError as error:
        raise PackError(f"plugin.toml: {error}") from error
    name = table.get("name")
    if not isinstance(name, str) or not NAME.fullmatch(name):
        raise PackError("plugin.toml: name must have a-z, 0-9 and '-' only")
    files = table.get("files", [])
    if table.get("entry_point") not in files:
        raise PackError("plugin.toml: entry_point must be in files")
    paths = ["plugin.toml"]
    for path in [*files, *table.get("assets", [])]:
        parts = path.split("/")
        if not all(PART.fullmatch(part) and part not in (".", "..")
                   for part in parts):
            raise PackError(f"plugin.toml: '{path}' is not a path in the plugin")
        if not (folder / path).is_file():
            raise PackError(f"plugin.toml lists '{path}', which is not there")
        if path not in paths:
            paths.append(path)
    return name, paths


def runs(file: Path, content: bytes) -> bool:
    on_disk = os.name != "nt" and file.stat().st_mode & 0o111 != 0
    return on_disk or content.startswith(PROGRAM_STARTS)


def pack(folder: Path, out: Path) -> Path:
    name, paths = listed_paths(folder)
    out.mkdir(parents=True, exist_ok=True)
    target = out / f"{name}.ivplugin"
    with zipfile.ZipFile(target, "w") as archive:
        for path in paths:
            content = (folder / path).read_bytes()
            entry = zipfile.ZipInfo(path)
            entry.compress_type = zipfile.ZIP_DEFLATED
            entry.create_system = UNIX
            mode = 0o100755 if runs(folder / path, content) else 0o100644
            entry.external_attr = mode << 16
            archive.writestr(entry, content)
    return target


def main() -> int:
    parser = argparse.ArgumentParser(description="Make the pack of a plugin.")
    parser.add_argument("folder", type=Path, help="the folder of the plugin")
    parser.add_argument("--out", type=Path, default=Path("dist"),
                        help="the folder of the pack (default: dist)")
    arguments = parser.parse_args()
    try:
        print(pack(arguments.folder, arguments.out))
    except (PackError, OSError) as error:
        print(f"pack.py: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
