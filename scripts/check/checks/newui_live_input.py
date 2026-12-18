"""The live status context (vk-rml-live) takes the pointer only over the status bar itself.

The status bar's document lives in its own RmlUi context (ssrmluihost.cpp, "vk-rml-live", the whole window) so its
4 Hz refresh never recaptures the main UI. The input view (ssnewui.cpp) asks liveHoverEl() whether the pointer is the
live context's; if so the main context is parked off screen and presses go to the live one. Over nothing, RmlUi's
hover is the context's root element (Context::GetElementAtPoint falls back to it), whose owner document is null, so a
bare `h != h->GetOwnerDocument()` test took the whole window for the status bar: at the login screen (and in world)
no click reached the login card, the windows or the bar (2026-12, Stream C1 07f1b61ec8).

Source rules (a silent runtime regression, no behaviour test without the viewer):
  OWNER    liveHoverEl() reads the hovered element's owner document, requires it non-null and owned by the status
           bar (SSNewUIStatus::ownsDocument), and returns nothing before the world (the status bar is not shown).
  ONLY     the live context's hover is read only by liveHoverEl() and the input view's hover-change tracker
           (lastLiveHover): every routing decision goes through the one guarded test.
  REST     moveTo routes again at rest when who has the pointer changes (liveRouted / liveBlocked), not only on a
           real move: else the main context stays parked and the next press at rest falls through to the world.
  SERIAL   the LLView paths that change hover geometry bump LLView::sGeometrySerial (LLViewerWindow::updateUI caches
           the hover set on it): translate, reshape, setOrigin, setMouseOpaque, setVisibleDirect, sortChildren.
"""
import re
from checks import _newui

NAME = 'newui-live-input'
STAGE = 'source'
DESCRIPTION = 'The live status context takes the pointer only over the status bar (owner document, rest routing, hover serial)'
GUARDS = ('Nothing clickable at the login screen (2026-12, Stream C1: the live context\'s root element, owner document '
          'null, counted as the status bar everywhere, so every press went to the live context).')

INPUT = 'indra/newview/ssnewui.cpp'
VIEW_H = 'indra/llui/llview.h'
VIEW_CPP = 'indra/llui/llview.cpp'


def _function(text, signature):
    at = text.find(signature)
    return _newui.block(text, at) if at >= 0 else ''


def run(ctx, result):
    view = _newui.code(_newui.read(ctx, INPUT))
    if not view:
        result.fail('ssnewui.cpp: not found')
        return

    # OWNER
    live = _function(view, 'Rml::Element* liveHoverEl() const')
    if not live:
        result.fail('ssnewui.cpp: the input view has no liveHoverEl(); update this check if the live routing moved')
    else:
        if 'GetOwnerDocument()' not in live or 'SSNewUIStatus::instance().ownsDocument(' not in live:
            result.fail('ssnewui.cpp: liveHoverEl() must require the hovered element\'s owner document and ask '
                        'SSNewUIStatus::ownsDocument (the live root element has no document and covers the window)')
        if re.search(r'\b(\w+)\s*!=\s*\1->GetOwnerDocument\(\)\s*\)\s*\?', live):
            result.fail('ssnewui.cpp: liveHoverEl() decides on `h != h->GetOwnerDocument()` alone: the live root '
                        'element passes it everywhere')
        if 'inWorld()' not in live:
            result.fail('ssnewui.cpp: liveHoverEl() must return nothing before the world (the status bar is hidden)')

    # ONLY
    for m in re.finditer(r'liveContext->GetHoverElement\(\)', view):
        if live and view.find(live) <= m.start() < view.find(live) + len(live):
            continue
        line = view[view.rfind('\n', 0, m.start()) + 1:view.find('\n', m.start())]
        nxt = view[m.end():view.find('}', m.end())]
        if 'lastLiveHover' in nxt:
            continue
        result.fail('ssnewui.cpp: the live context\'s hover read outside liveHoverEl(): ' + line.strip())

    # REST
    move = _function(view, 'void moveTo(S32 x, S32 y, MASK mask)')
    if not move:
        result.fail('ssnewui.cpp: the input view has no moveTo(); update this check if it moved')
    elif 'liveRouted' not in move or 'liveBlocked' not in move or 'mainModalBlocksLive()' not in move:
        result.fail('ssnewui.cpp: moveTo must route the pointer again at rest when the live/main split changes '
                    '(liveRouted, liveBlocked from mainModalBlocksLive())')

    # SERIAL
    header = _newui.code(_newui.read(ctx, VIEW_H))
    source = _newui.code(_newui.read(ctx, VIEW_CPP))
    for name in ('setMouseOpaque', 'setVisibleDirect', 'sortChildren', 'setOrigin'):
        m = re.search(r'\b' + name + r'\s*\([^)]*\)\s*\{[^\n]*', header)
        if not m or 'sGeometrySerial' not in m.group(0):
            result.fail('llview.h: %s must bump LLView::sGeometrySerial when it changes something (the hover cache)' % name)
    for sig in ('void LLView::translate(S32 x, S32 y)', 'void LLView::reshape(S32 width, S32 height, bool called_from_parent)',
                'void LLView::setRect(const LLRect& rect)', 'void LLView::setVisible(bool visible)'):
        body = _function(source, sig)
        if not body or 'sGeometrySerial' not in body:
            result.fail('llview.cpp: %s must bump LLView::sGeometrySerial (the hover cache)' % sig.split('(')[0])
