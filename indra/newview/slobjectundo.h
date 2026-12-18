// The Edit window's undo (owner, 2026-12-14): every change made while it is open -- placement, shape, faces (textures,
// colours, materials), features (light, flexible, probe...), physics, click action, name and description -- goes back
// with Ctrl+Z and comes again with Ctrl+Y, each object to its own earlier value.
//
// How: an action (a press or key in the Edit window, a press in the world while it is open) keeps the selected objects
// as they are; once the pointer is let go and nothing has been done for a moment, what differs from that is one step.
// A drag or a scrub is one step; changes nobody made here (a script moving a part) are never recorded, since no
// action came before them. A step puts back only what it changed, and only on objects still there and modifiable.
#pragma once

#include "stdtypes.h"

class SLObjectUndo
{
public:
    static void setActive(bool active); // the Edit window open (closed: the history goes)
    static bool active();
    static void mark();                 // an action is about to change the selection: keep it as it is (once)
    static void tick(F64 now);          // each frame while active: a press in the world, a step once things settle
    static bool canUndo();
    static bool canRedo();
    static bool undo();                 // true when a step went back
    static bool redo();
};
