# /// script
# requires-python = ">=3.15"
# dependencies = ["fonttools>=4.60"]
# ///
"""Cuts Noto Sans CJK KR down to the letters of Korean, for assets/fonts.

    uv run scripts/subset_hangul_font.py NotoSansCJKkr-Regular.otf \\
        assets/fonts/NotoSansCJKkr-Hangul.otf

The source is Sans/OTF/Korean/NotoSansCJKkr-Regular.otf of
https://github.com/notofonts/noto-cjk (16.4 MB). What is kept, 1.6 MB:

- every Hangul syllable and jamo,
- CJK punctuation, kana and full-width forms, which Korean text uses too,
- general punctuation, arrows, boxes and other symbols the bundled Latin fonts
  may lack.

Chinese characters, Hanja included, are left out: they are most of the size.
"""

import argparse
import sys
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont

# Ranges of code points kept, last included.
KEPT_RANGES = [
    (0x1100, 0x11FF),  # Hangul jamo
    (0x2000, 0x2BFF),  # punctuation, letterlike, arrows, maths, boxes, shapes
    (0x3000, 0x303F),  # CJK symbols and punctuation
    (0x3040, 0x30FF),  # hiragana and katakana
    (0x3130, 0x318F),  # Hangul compatibility jamo
    (0x3200, 0x32FF),  # enclosed CJK letters, such as circled Hangul
    (0xA960, 0xA97F),  # Hangul jamo extended A
    (0xAC00, 0xD7A3),  # Hangul syllables
    (0xD7B0, 0xD7FF),  # Hangul jamo extended B
    (0xFF00, 0xFFEF),  # half-width and full-width forms
]


def code_points(font: TTFont) -> set[int]:
    """The kept code points that the font has."""
    has = font.getBestCmap()
    return {
        point
        for first, last in KEPT_RANGES
        for point in range(first, last + 1)
        if point in has
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    arguments = parser.parse_args()

    font = TTFont(arguments.source)
    points = code_points(font)
    options = subset.Options()
    options.layout_features = ["*"]  # vertical forms and the like
    options.name_IDs = ["*"]  # the copyright and licence notes stay
    options.notdef_outline = True
    options.hinting = False  # Dear ImGui does not hint
    subsetter = subset.Subsetter(options)
    subsetter.populate(unicodes=points)
    subsetter.subset(font)
    font.save(arguments.output)
    size = arguments.output.stat().st_size
    print(f"{len(points)} characters, {size / 1e6:.2f} MB: {arguments.output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
