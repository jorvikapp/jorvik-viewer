/**
 * @file lluploadprogressview.h
 * @brief Background uploads (#1443): the compact progress bars in the top-right corner.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 * $/LicenseInfo$
 */

#ifndef LL_LLUPLOADPROGRESSVIEW_H
#define LL_LLUPLOADPROGRESSVIEW_H

#include "llview.h"

#include <vector>

#include "lluploadqueue.h"

// What a batch's bar says and how full it is, shared by the classic bars and the new interface's (ssnewuinotices.cpp).
namespace lluploadbar
{
    enum class Tone { Dim, Done, Failed, Warn };
    constexpr size_t kMostBars = 6;
    std::string status(const LLUploadTracker& tracker, const LLUploadTracker::Batch& b, Tone& tone);
    std::string counts(const LLUploadTracker::Batch& b); // "3 of 8  L$40" (empty for one item, nothing charged)
    F32  fraction(const LLUploadTracker::Batch& b);
    bool cancellable(const LLUploadTracker& tracker, const LLUploadTracker::Batch& b);
    void open(U32 batch);   // its last item, shown in inventory (focus left where it was)
}

// One bar per upload batch (LLUploadTracker), stacked down from the world view's top-right
// corner. Drawn over the world, a child of the root view: it never takes keyboard focus, and
// the mouse goes through it except on a bar (x cancels what is not yet sent; a click on a
// finished bar shows its item in inventory, without moving focus).
class LLUploadProgressView : public LLView
{
public:
    static LLUploadProgressView* create();   // LLViewerWindow::initBase

    void draw() override;
    bool handleMouseDown(S32 x, S32 y, MASK mask) override;
    bool handleHover(S32 x, S32 y, MASK mask) override;
    bool handleToolTip(S32 x, S32 y, MASK mask) override;

protected:
    LLUploadProgressView(const LLView::Params& p);
    friend class LLUICtrlFactory;

private:
    struct Hit
    {
        LLRect mBar;
        LLRect mCancel;     // empty: nothing to cancel
        U32    mBatch = 0;
        std::string mTip;
    };
    const Hit* hitAt(S32 x, S32 y) const;

    std::vector<Hit> mHits;     // the bars drawn last frame
    S32 mHoverX = -1, mHoverY = -1;
};

#endif // LL_LLUPLOADPROGRESSVIEW_H
