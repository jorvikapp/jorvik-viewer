/**
 * @file slstandardkeys.h
 * @brief The standard editing keys every editor shares, fixed on purpose (owner decision
 *        2026-12-15): undo and redo are not key commands and are not rebindable anywhere.
 *        Undo Ctrl+Z; redo Ctrl+Y or Ctrl+Shift+Z.
 */
#ifndef SL_SLSTANDARDKEYS_H
#define SL_SLSTANDARDKEYS_H

#include "llkeyboard.h"

namespace SLStandardKeys
{
    inline bool isUndo(KEY key, MASK mask) { return key == 'Z' && mask == MASK_CONTROL; }
    inline bool isRedo(KEY key, MASK mask)
    {
        return (key == 'Y' && mask == MASK_CONTROL) || (key == 'Z' && mask == (MASK_CONTROL | MASK_SHIFT));
    }
}

#endif // SL_SLSTANDARDKEYS_H
