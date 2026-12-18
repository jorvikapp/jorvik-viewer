#!/usr/bin/env python3
"""Render the Chat panel's cards offscreen (CPU only, Mesa llvmpipe): the #265 animated image cards at two play times
("newui-chat-anim-0/1-": the frames differ, picked by sschatimageplay.h and put on the cards in view through
ssnewuichatcardview.h, as the viewer does) and the still / place / profile cards ("newui-chat-cards-").

The method of outfits_render.py: builds the standalone software renderer from THIS tree (every unit, linked with the
libraries of a configured lab tree, --lab-tree; not a viewer build), writes the lab's icons and fixture pictures
(newui_lab_icons.py: fixture-anim-<n>.png are the animation's frames), and renders at 1920x1080 and 3840x2160, UI
scale 1 and 1.5, dark and light. The log (render-<w>x<h>.log) says which animated cards were in view and their frame.

    python3 -I scripts/ui/chat_cards_render.py --out /path/outside/the/worktree
"""
import argparse
import os
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from camera_layers_render import DEFAULT_LAB, OBJ_DIR, compile_unit, link  # noqa: E402

SCENES = "newui-chat-anim-,newui-chat-cards-"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--lab-tree", type=Path, default=DEFAULT_LAB)
    ap.add_argument("--skip-build", action="store_true", help="reuse the renderer already in --out/lab")
    a = ap.parse_args()
    out = a.out.resolve()
    assert "/.claude/" not in str(out)
    lab_dir = out / "lab"
    lab_dir.mkdir(parents=True, exist_ok=True)
    exe = lab_dir / "newui_software_render"
    if not a.skip_build:
        o1, o2 = lab_dir / "rmluilab_software.o", lab_dir / "ssnewuikitstyle.o"
        compile_unit(a.lab_tree, "indra/rmluilab/rmluilab_software.cpp", OBJ_DIR + "/__/rmluilab/rmluilab_software.cpp.o", o1)
        compile_unit(a.lab_tree, "indra/newview/ssnewuikitstyle.cpp", OBJ_DIR + "/ssnewuikitstyle.cpp.o", o2)
        link(a.lab_tree, exe, (o1, o2))
    icons = out / "icons"
    icons.mkdir(exist_ok=True)
    subprocess.run([sys.executable, "-I", str(HERE / "newui_lab_icons.py"), str(icons)], check=True)
    env = dict(os.environ, LIBGL_ALWAYS_SOFTWARE="1", GALLIUM_DRIVER="llvmpipe", MESA_LOADER_DRIVER_OVERRIDE="llvmpipe",
               __EGL_VENDOR_LIBRARY_FILENAMES="/usr/share/glvnd/egl_vendor.d/50_mesa.json", EGL_PLATFORM="surfaceless",
               LP_NUM_THREADS="4", DISPLAY="", WAYLAND_DISPLAY="", SL_NEWUI_RENDER_ONLY=SCENES)
    env.pop("SL_CAMERA_FIXTURES", None)
    for w, h in ((1920, 1080), (3840, 2160)):
        shots = out / ("%dx%d" % (w, h))
        shots.mkdir(exist_ok=True)
        with (out / ("render-%dx%d.log" % (w, h))).open("w") as log:
            subprocess.run(["nice", "-n", "19", str(exe), str(a.lab_tree), str(icons), str(shots), str(w), str(h)],
                           env=env, stdout=log, stderr=subprocess.STDOUT, check=True)
    print("rendered into", out)


if __name__ == "__main__":
    main()
