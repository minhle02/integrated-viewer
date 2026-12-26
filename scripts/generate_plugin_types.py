"""Makes the names of keys and icons for lua-language-server.

    python3 scripts/generate_plugin_types.py

It reads the tables that the app uses (modules/plugin/core/src/KeyNameData.inc
and IconNameData.inc, which generate_plugin_tables.py makes), and writes
docs/features/plugin-platform/types/iv-names.lua. So the editor knows exactly
the names that the app takes. Run it after generate_plugin_tables.py.
"""

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "modules/plugin/core/src"
OUTPUT = ROOT / "docs/features/plugin-platform/types/iv-names.lua"
ROW = re.compile(r'\{"([^"]+)", (\d+)U\},')


def names(table: Path) -> list[str]:
    found = [name for name, _ in ROW.findall(table.read_text())]
    if not found:
        sys.exit(f"no names in {table}")
    return found


def alias(name: str, title: str, values: list[str]) -> list[str]:
    lines = [f"---{title}", f"---@alias {name}"]
    lines += [f'---| "{value}"' for value in values]
    return lines + [""]


def main() -> int:
    keys = names(SOURCE / "KeyNameData.inc")
    icons = names(SOURCE / "IconNameData.inc")
    lines = [
        "---@meta",
        "-- Made by scripts/generate_plugin_types.py. Do not change it by hand.",
        "",
    ]
    lines += alias("IvKeyName", "Android's key names, with no KEYCODE_.", keys)
    lines += alias("IvIconName", "Lucide's icon names.", icons)
    OUTPUT.write_text("\n".join(lines))
    print(f"{OUTPUT.relative_to(ROOT)}: {len(keys)} keys, {len(icons)} icons")
    return 0


if __name__ == "__main__":
    sys.exit(main())
