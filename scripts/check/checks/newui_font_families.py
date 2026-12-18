"""Every font family the new interface's styles name is one it loads.

FAMILIES  each `font-family:` in the new interface's styles (indra/newview/ss*.h / ss*.cpp) names only faces that
          SSNewUIKit::loadFonts or the RmlUi host load: Inter, DejaVu Sans, DejaVu Sans Mono, Twitter Color Emoji
          (TwemojiSVG.ttf). An unloaded family draws its text blank (the script outline asked for Cascadia Mono,
          2026-12-08).
"""
import re
from pathlib import Path

NAME = 'newui-font-families'
STAGE = 'source'
DESCRIPTION = 'the new interface names only the font families it loads'
GUARDS = 'Text drawn blank because its style asks for a font family the interface never loads.'

LOADED = {"inter", "dejavu sans", "dejavu sans mono", "twitter color emoji"}
FAMILY = re.compile(r"font-family\s*:\s*([^;}\"\n]*(?:\"[^\"]*\"[^;}\n]*)*)\s*[;}]")


def run(ctx, result):
    newview = Path(ctx.root) / "indra" / "newview"
    bad = []
    for path in sorted(list(newview.glob("ss*.h")) + list(newview.glob("ss*.cpp"))):
        text = path.read_text(encoding="utf-8", errors="replace")
        for hit in FAMILY.finditer(text):
            for face in hit.group(1).split(","):
                name = face.strip().strip("\"'").strip().lower()
                if name and "+" not in name and name not in LOADED:  # (a name built in code is not a style's)
                    line = text.count("\n", 0, hit.start()) + 1
                    bad.append("FAMILIES: %s:%d asks for font family '%s', which is never loaded"
                               % (path.name, line, face.strip()))
    for b in bad:
        result.fail(b)
    result.summary = "every font-family in the new interface's styles is a loaded face"
