# Jorvik dark widget images

The widget, container, window, bottomtray, navbar and build images in this skin
were recoloured to a dark, Alchemy-like look. Each one is a derivative of the
Linden Lab default skin image of the same name (CC BY-SA 3.0); the derivatives
are under the same licence.

No Alchemy artwork is included. The Alchemy skin images were only *measured*:
- `scripts/content_tools/jorvik_skin_recolour.py` keeps the LL image's shape and
  detail and maps its luminance through a tone curve sampled from the matching
  Alchemy image (plus its alpha distribution).
- `scripts/content_tools/jorvik_skin_flat.py` (PushButton_*) keeps the LL alpha
  mask and fills it with three measured colours: outer edge, second ring, interior.

Checkbox_* and the icons are LL's originals, unchanged.

Regenerate:
    python3 -I scripts/content_tools/jorvik_skin_recolour.py <alchemy>/skins/alchemy/textures indra/newview/skins/default/textures <out>
    python3 -I scripts/content_tools/jorvik_skin_flat.py <alchemy>/skins/alchemy/textures indra/newview/skins/default/textures <out> 'widgets/PushButton_*.png'
(then copy <out> over the textures folder, skipping widgets/Checkbox_*).
