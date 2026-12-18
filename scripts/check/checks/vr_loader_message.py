"""Regression guard for the packages that provide the OpenXR loader on Linux (#1072).

On Linux Slipstream does not ship libopenxr_loader.so.1: the distribution's package provides it. So the packages must
pull it in:
  - the .deb Recommends libopenxr-loader1 (scripts/packaging/deb/depends.extra).
  - the AUR / pacman PKGBUILD (and its .SRCINFO) optdepends on openxr.
"""
import re

NAME = "vr-loader-message"
STAGE = "source"
DESCRIPTION = "deb Recommends and AUR optdepends list the OpenXR loader"
GUARDS = "Packages that never pull the distribution's OpenXR loader in (Linux VR missing its loader)."

DEB = "scripts/packaging/deb/depends.extra"
PKGBUILD = "scripts/packaging/aur/PKGBUILD"
SRCINFO = "scripts/packaging/aur/.SRCINFO"


def _read(ctx, rel):
    with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
        return f.read()


def run(ctx, result):
    deb = _read(ctx, DEB)
    recs = [r.strip() for line in deb.splitlines() if line.startswith("Recommends:")
            for r in line[len("Recommends:"):].split(",")]
    if not any("libopenxr-loader1" in [a.strip() for a in r.split("|")] for r in recs):
        result.fail("%s: Recommends must include libopenxr-loader1 (the system OpenXR loader for VR)" % DEB)

    pkgbuild = _read(ctx, PKGBUILD)
    m = re.search(r"^optdepends=\((.*?)^\)", pkgbuild, re.S | re.M)
    if not m or not re.search(r"'openxr:[^']*'", m.group(1)):
        result.fail("%s: optdepends must include 'openxr: ...' (the OpenXR loader for VR)" % PKGBUILD)
    if not re.search(r"^\toptdepends = openxr:", _read(ctx, SRCINFO), re.M):
        result.fail("%s: optdepends = openxr: ... missing (keep it in step with the PKGBUILD)" % SRCINFO)

    result.summary = "deb Recommends and AUR optdepends name the OpenXR loader"
