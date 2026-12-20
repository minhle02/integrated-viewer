"""Makes the tables of key names and icon names that plugins use.

    python3 scripts/generate_plugin_tables.py KeyEvent.java codepoints.json \\
        modules/plugin/core/src

Sources:

- KeyEvent.java: frameworks/base/core/java/android/view/KeyEvent.java of AOSP,
  tag android-16.0.0_r1 (API level 36). Each KEYCODE_ constant gives one name,
  with no KEYCODE_ prefix.
- codepoints.json: font/codepoints.json of the npm package lucide-static 1.86.0,
  the version of assets/fonts/lucide.ttf.

It writes KeyNameData.inc and IconNameData.inc, sorted by name for a binary
search. With --check, it also reads the icon headers of the UI kit and the
viewer, and fails if a constant of theirs has another code point than the table.
"""

import argparse
import json
import re
import sys
from pathlib import Path

CONSTANT = re.compile(r"public static final int KEYCODE_(\w+)\s*=\s*(\d+);")
ICON_LINE = re.compile(r'ICON_(\w+) = "((?:\\x[0-9a-f]{2})+)";')


def key_names(source: Path) -> list[tuple[str, int]]:
    found = {}
    for name, code in CONSTANT.findall(source.read_text()):
        found[name] = int(code)
    return sorted(found.items())


def icon_names(source: Path) -> list[tuple[str, int]]:
    return sorted(json.loads(source.read_text()).items())


def write(path: Path, title: str, rows: list[tuple[str, int]]) -> None:
    lines = [f"// {line}" for line in title.strip().splitlines()]
    lines += [f'{{"{name}", {value}U}},' for name, value in rows]
    path.write_text("\n".join(lines) + "\n")


def check(table: dict[str, int], headers: list[Path]) -> int:
    wrong = 0
    for header in headers:
        for constant, escaped in ICON_LINE.findall(header.read_text()):
            text = bytes.fromhex(escaped.replace("\\x", "")).decode("utf-8")
            name = constant.lower().replace("_", "-")
            if len(text) != 1 or table.get(name) != ord(text):
                print(f"{header.name}: ICON_{constant} does not match {name}")
                wrong += 1
    return wrong


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("key_event")
    parser.add_argument("codepoints")
    parser.add_argument("output")
    parser.add_argument("--check", nargs="*", default=[])
    args = parser.parse_args()
    keys = key_names(Path(args.key_event))
    icons = icon_names(Path(args.codepoints))
    out = Path(args.output)
    write(out / "KeyNameData.inc", """
Made by scripts/generate_plugin_tables.py: do not edit.
Source: frameworks/base/core/java/android/view/KeyEvent.java of AOSP,
tag android-16.0.0_r1 (API level 36). The names have no KEYCODE_ prefix.
""", keys)
    write(out / "IconNameData.inc", """
Made by scripts/generate_plugin_tables.py: do not edit.
Source: font/codepoints.json of lucide-static 1.86.0, the version of
assets/fonts/lucide.ttf.
""", icons)
    print(f"{len(keys)} key names, {len(icons)} icon names")
    return 1 if check(dict(icons), [Path(p) for p in args.check]) else 0


if __name__ == "__main__":
    sys.exit(main())
