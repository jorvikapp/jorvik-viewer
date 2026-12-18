// #703 The new mini map's objects and parcel lines (board 46): two square pictures drawn as the classic mini map draws its
// own (LLViewerObjectList::renderObjectsForMap, LLNetMap::renderPropertyLines), laid on the ground as quads.
#ifndef SS_MINIMAPLAYERS_H
#define SS_MINIMAPLAYERS_H

#include "llimage.h"
#include "llpointer.h"
#include "llviewerobjectlist.h"
#include "ssminimapmodel.h"
#include "v3dmath.h"

#include <vector>

class LLViewerTexture;

class SSMiniMapLayers final : public LLMinimapObjectCanvas
{
public:
    // Brings both pictures up to date for a map `sizeDp` wide at `pxPerM` dp a meter (`dp`: pixels a dp), around `centre`,
    // and adds the ones shown to `out`, placed from `me`. Objects are redrawn a slice a frame, as the classic map does.
    void update(const LLVector3d& me, const LLVector3d& centre, float sizeDp, float pxPerM, float dp, bool objects, bool parcels,
                F64 now, std::vector<ssmm::Ground>& out);
    void reset();

    bool dotVisible(F32 radius_meters) const override;
    void renderScaledPointGlobal(const LLVector3d& pos, const LLColor4U& color, F32 radius_meters) override;

private:
    // A picture on the map: where it is, at what scale.
    struct Shown
    {
        LLPointer<LLViewerTexture> tex;
        LLVector3d                 centre;
        F32                        tpm  = 0.f;
        int                        size = 0;
    };
    struct Layer
    {
        LLPointer<LLImageRaw> raw;
        LLVector3d            centre; // being drawn around (the anchor when it began)
        // shown: on the map; pending: a picture for a new place or scale, shown once the GPU has it (the old one stays,
        // in its own place, until then: a picture changed in place reaches the GPU a frame or more after its place)
        Shown                 shown, pending;
    };
    bool make(Layer& l);
    void finish(Layer& l);
    void place(Layer& l, const LLVector3d& me, float area, std::vector<ssmm::Ground>& out);

    Layer  mObjects, mParcels;
    int    mSize   = 0;    // texels a side
    F32    mTPM    = 0.f;  // texels a meter
    LLVector3d mAnchor;    // the pictures are drawn around it (ssmm::layerReanchor)
    bool   mAnchored = false;
    bool   mPass   = false;
    size_t mCursor = 0;
    F64    mObjectsAt = 0.0, mParcelsAt = 0.0;
};

#endif
