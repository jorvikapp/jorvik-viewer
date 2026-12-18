// #703 The new mini map's objects and parcel lines (ssminimaplayers.h).
#include "llviewerprecompiledheaders.h"

#include "ssminimaplayers.h"

#include "llnetmap.h"
#include "lluicolortable.h"
#include "llviewercontrol.h"
#include "llviewerregion.h"
#include "llviewertexture.h"
#include "llworld.h"
#include "ssrmluiatlas.h"

#include <cmath>

bool SSMiniMapLayers::make(Layer& l)
{
    if (l.raw.notNull() && l.raw->getWidth() == mSize)
        return false;
    l.raw = new LLImageRaw(mSize, mSize, 4);
    memset(l.raw->getData(), 0, size_t(mSize) * mSize * 4);
    return true;
}

// A drawing done: in place when it is where and at the scale the picture on the map is (only what is in it changed),
// else a fresh picture for the new place, shown once it is on the GPU (place()).
void SSMiniMapLayers::finish(Layer& l)
{
    auto same = [&](const Shown& p) { return p.tex.notNull() && p.centre == l.centre && p.tpm == mTPM && p.size == mSize; };
    if (same(l.pending))
        l.pending.tex->setSubImage(l.raw, 0, 0, mSize, mSize);
    else if (same(l.shown) && l.pending.tex.isNull())
        l.shown.tex->setSubImage(l.raw, 0, 0, mSize, mSize);
    else
        l.pending = { LLViewerTextureManager::getLocalTexture(l.raw.get(), false), l.centre, mTPM, mSize };
}

void SSMiniMapLayers::reset()
{
    mObjects = Layer();
    mParcels = Layer();
    mSize     = 0;
    mPass     = false;
    mAnchored = false;
}

bool SSMiniMapLayers::dotVisible(F32 radius_meters) const { return ll_round(2.f * radius_meters * mTPM) > 0; }

// As LLNetMap::renderPoint (a dot at the same height as you: a filled square).
void SSMiniMapLayers::renderScaledPointGlobal(const LLVector3d& pos, const LLColor4U& color, F32 radius_meters)
{
    const S32 diameter = ll_round(2.f * radius_meters * mTPM);
    if (diameter <= 0 || mObjects.raw.isNull())
        return;
    const LLVector3 local(pos - mObjects.centre);
    const S32       x0 = ll_round(local.mV[VX] * mTPM + mSize / 2), y0 = ll_round(local.mV[VY] * mTPM + mSize / 2);
    if (x0 < 0 || x0 >= mSize || y0 < 0 || y0 >= mSize)
        return;
    U32*      data = reinterpret_cast<U32*>(mObjects.raw->getData());
    const S32 neg = diameter / 2, posr = diameter - neg;
    for (S32 y = llmax(0, y0 - neg); y < llmin(mSize, y0 + posr); ++y)
        for (S32 x = llmax(0, x0 - neg); x < llmin(mSize, x0 + posr); ++x)
            data[x + y * mSize] = color.asRGBA();
}

// A picture's quad (the pending one in its place as soon as the GPU has it).
void SSMiniMapLayers::place(Layer& l, const LLVector3d& me, float area, std::vector<ssmm::Ground>& out)
{
    if (l.pending.tex.notNull() && !SSRmlUiAtlas::instance().viewerImageSource(l.pending.tex, area).empty())
    {
        l.shown   = l.pending;
        l.pending = Shown();
    }
    if (l.shown.tex.isNull() || l.shown.tpm <= 0.f)
        return;
    ssmm::Ground g;
    g.source = SSRmlUiAtlas::instance().viewerImageSource(l.shown.tex, area);
    if (g.source.empty())
        return;
    const F32        widthM = F32(l.shown.size) / l.shown.tpm;
    const LLVector3d d      = l.shown.centre - me;
    g.swOffsetM = { F32(d.mdV[VX]) - widthM * .5f, F32(d.mdV[VY]) - widthM * .5f };
    g.widthM    = widthM;
    out.push_back(std::move(g));
}

void SSMiniMapLayers::update(const LLVector3d& me, const LLVector3d& centre, float sizeDp, float pxPerM, float dp, bool objects,
                             bool parcels, F64 now, std::vector<ssmm::Ground>& out)
{
    if (!objects && !parcels)
    {
        if (mSize)
            reset();
        return;
    }
    // the picture covers the map's diagonal (it turns with the camera) and a margin (ssmm::kLayerMargin), at the classic
    // one's resolution
    const float diagPx = sizeDp * dp * 1.41421356f;
    const F32   diagM  = sizeDp * 1.41421356f / llmax(pxPerM, 1e-4f);
    const int   size   = ssmm::layerImageSize(diagPx * ssmm::kLayerMargin);
    const F32   tpm    = F32(size) / (diagM * ssmm::kLayerMargin);
    const bool  moved  = !mAnchored || ssmm::layerReanchor(F32(dist_vec(mAnchor, centre)), diagM);
    if (size != mSize || std::fabs(tpm - mTPM) > mTPM * .001f || moved)
    {
        mSize     = size;
        mTPM      = tpm;
        mAnchor   = centre;
        mAnchored = true;
        mPass     = false; // (drawn again at once; the pictures shown stay meanwhile, in their place and scale)
        mObjectsAt = mParcelsAt = 0.0;
    }
    const float area = diagPx * diagPx;
    if (objects)
    {
        make(mObjects);
        static LLCachedControl<F32> interval(gSavedSettings, "SlipstreamMinimapObjectUpdateInterval", 0.1f);
        static LLCachedControl<U32> perFrame(gSavedSettings, "SlipstreamMinimapObjectsPerFrame", 4000);
        if (!mPass && now - mObjectsAt >= llclamp(F64(interval()), 0.01, 60.0))
        {
            mPass           = true;
            mCursor         = 0;
            mObjects.centre = mAnchor;
            memset(mObjects.raw->getData(), 0, size_t(mSize) * mSize * 4);
        }
        if (mPass)
        {
            {
                LLImageDataLock lock(mObjects.raw);
                mCursor = gObjectList.renderObjectsForMap(*this, mCursor, llmax(U32(perFrame()), 64U));
            }
            if (mCursor >= gObjectList.getMapObjectCount())
            {
                finish(mObjects);
                mPass      = false;
                mObjectsAt = now;
            }
        }
    }
    else if (mObjects.raw.notNull())
        mObjects = Layer();
    if (parcels)
    {
        // redrawn around the anchor when it moved, and every second for the parcels' own changes
        const bool fresh = make(mParcels);
        if (fresh || mParcelsAt <= 0.0 || now - mParcelsAt >= 1.0)
        {
            static LLUIColor lineColor = LLUIColorTable::instance().getColor("MapParcelOutlineColor", LLColor4::white);
            mParcels.centre = mAnchor;
            memset(mParcels.raw->getData(), 0, size_t(mSize) * mSize * 4);
            for (LLViewerRegion* region : LLWorld::getInstance()->getRegionList())
                LLNetMap::renderPropertyLines(mParcels.raw, mAnchor, mTPM, region,
                                              region->isAlive() ? LLColor4U(lineColor.get()) : LLColor4U(255, 128, 128, 255));
            finish(mParcels);
            mParcelsAt = now;
        }
    }
    else if (mParcels.raw.notNull())
        mParcels = Layer();
    place(mObjects, me, area, out); // (the parcels' lines over the objects, as the classic map)
    place(mParcels, me, area, out);
}
