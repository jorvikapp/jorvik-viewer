"""Fail if an XUI file names a UI image that the skin's textures.xml does not declare."""
import glob
import os
import xml.etree.ElementTree as ET

NAME = "xui-images"
STAGE = "source"
DESCRIPTION = "every image an XUI attribute names is declared in textures.xml (or is a texture file)"
GUARDS = ("a name with no textures.xml entry falls back to the shared default texture and draws a "
          "grey square; Photo Studio's Look Save button (image_overlay=\"Script_Save\") crashed "
          "1.6.0 Beta 7 on open (#1808 / #1814) when that fallback was also left out of the UI "
          "image list")

# Attributes with "image" in the name that do not name an image.
NOT_IMAGES = frozenset((
    "scale_image", "combo_button.scale_image", "images_per_sec", "bg_image_always_focused",
    "default_image_id", "default_image_name",     # texture picker asset defaults, not skin images
    "bg_alpha_image_overlay", "bg_opaque_image_overlay",   # colours
))
NOT_IMAGE_SUFFIXES = ("_color", "_color_disabled", "_pad", "_alignment", "_enable")

# Inherited Linden references with no entry, left as they are (they draw the default texture;
# none is in a path that has crashed). Do not add to this list: declare the image instead.
KNOWN_MISSING = frozenset((
    "Combobox_Over",                    # widgets/drop_down.xml
    "SegmentedBtn_Left_On_Selected",    # floater_animation_bvh_preview.xml
    "SegmentedBtn_Right_On_Selected",   # floater_animation_bvh_preview.xml
))


def names_attr(key):
    return "image" in key and key not in NOT_IMAGES and not key.endswith(NOT_IMAGE_SUFFIXES)


def run(ctx, result):
    skins = ctx.path("indra/newview/skins")
    declared = set()
    for path in glob.glob(os.path.join(skins, "*", "textures", "textures.xml")):
        for tex in ET.parse(path).getroot().iter("texture"):
            if tex.get("name"):
                declared.add(tex.get("name"))
    texture_dir = os.path.join(skins, "default", "textures")

    files = sorted(glob.glob(os.path.join(skins, "*", "xui", "**", "*.xml"), recursive=True))
    refs = 0
    missing = 0
    for path in files:
        try:
            tree = ET.parse(path)
        except ET.ParseError:
            continue                    # the xui check reports malformed files
        for el in tree.getroot().iter():
            for key, value in el.attrib.items():
                if not names_attr(key) or not value or value == "none":
                    continue
                refs += 1
                if value in declared or value in KNOWN_MISSING:
                    continue
                if os.path.isfile(os.path.join(texture_dir, value)):
                    continue
                missing += 1
                result.fail("%s: <%s %s=\"%s\">: no texture named %s in textures.xml"
                            % (ctx.relative(path), el.tag, key, value, value))
    result.summary = "%d image references in %d files, %d undeclared" % (refs, len(files), missing)
