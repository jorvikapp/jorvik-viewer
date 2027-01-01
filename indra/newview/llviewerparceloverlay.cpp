/**
 * @file llviewerparceloverlay.cpp
 * @brief LLViewerParcelOverlay class implementation
 *
 * $LicenseInfo:firstyear=2002&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010, Linden Research, Inc.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *
 * Linden Research, Inc., 945 Battery Street, San Francisco, CA  94111  USA
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"
#include "slbuildmode.h"

#include "llviewerparceloverlay.h"

// indra includes
#include "llparcel.h"
#include "llfloaterreg.h"
#include "llgl.h"
#include "llrender.h"
#include "lluicolor.h"
#include "v4color.h"
#include "v2math.h"

// newview includes
#include "llagentcamera.h"
#include "llviewertexture.h"
#include "llviewercontrol.h"
#include "llsurface.h"
#include "llviewerregion.h"
#include "llviewercamera.h"
#include "llviewertexturelist.h"
#include "llselectmgr.h"
#include "llfloatertools.h"
#include "llwin32headers.h"
#include "pipeline.h"


static constexpr U8  OVERLAY_IMG_COMPONENTS = 4;
static constexpr F32 LINE_WIDTH = 0.0625f;

bool LLViewerParcelOverlay::sColorSetInitialized = false;
LLUIColor LLViewerParcelOverlay::sAvailColor;
LLUIColor LLViewerParcelOverlay::sOwnedColor;
LLUIColor LLViewerParcelOverlay::sGroupColor;
LLUIColor LLViewerParcelOverlay::sSelfColor;
LLUIColor LLViewerParcelOverlay::sForSaleColor;
LLUIColor LLViewerParcelOverlay::sAuctionColor;
LLViewerParcelOverlay::update_signal_t* LLViewerParcelOverlay::mUpdateSignal = NULL;

LLViewerParcelOverlay::LLViewerParcelOverlay(LLViewerRegion* region, F32 region_width_meters)
:   mRegion( region ),
    mParcelGridsPerEdge( S32( region_width_meters / PARCEL_GRID_STEP_METERS ) ),
    mDirty( false ),
    mTimeSinceLastUpdate(),
    mOverlayTextureIdx(-1)
{
    if (!sColorSetInitialized)
    {
        sColorSetInitialized = true;
        sAvailColor = LLUIColorTable::instance().getColor("PropertyColorAvail").get();
        sOwnedColor = LLUIColorTable::instance().getColor("PropertyColorOther").get();
        sGroupColor = LLUIColorTable::instance().getColor("PropertyColorGroup").get();
        sSelfColor = LLUIColorTable::instance().getColor("PropertyColorSelf").get();
        sForSaleColor = LLUIColorTable::instance().getColor("PropertyColorForSale").get();
        sAuctionColor = LLUIColorTable::instance().getColor("PropertyColorAuction").get();
    }

    // Create a texture to hold color information.
    // 4 components
    // Use mipmaps = false, clamped, NEAREST filter, for sharp edges
    mImageRaw = new LLImageRaw(mParcelGridsPerEdge, mParcelGridsPerEdge, OVERLAY_IMG_COMPONENTS);
    mTexture = LLViewerTextureManager::getLocalTexture(mImageRaw.get(), false);
    mTexture->setAddressMode(LLTexUnit::TAM_CLAMP);

    //
    // Initialize the GL texture with empty data.
    //
    // Create the base texture.
    U8* raw = mImageRaw->getData();
    const S32 COUNT = mParcelGridsPerEdge * mParcelGridsPerEdge * OVERLAY_IMG_COMPONENTS;
    for (S32 i = 0; i < COUNT; i++)
    {
        raw[i] = 0;
    }
    //mTexture->setSubImage(mImageRaw, 0, 0, mParcelGridsPerEdge, mParcelGridsPerEdge);

    // Create storage for ownership information from simulator
    // and initialize it.
    mOwnership = new U8[ mParcelGridsPerEdge * mParcelGridsPerEdge ];
    for (S32 i = 0; i < mParcelGridsPerEdge * mParcelGridsPerEdge; i++)
    {
        mOwnership[i] = PARCEL_PUBLIC;
    }

    gPipeline.markGLRebuild(this);
}


LLViewerParcelOverlay::~LLViewerParcelOverlay()
{
    if (mUpdateSignal)
    {
        mUpdateSignal->disconnect_all_slots();
        delete mUpdateSignal;
        mUpdateSignal = nullptr;
    }

    delete[] mOwnership;
    mOwnership = NULL;
    mImageRaw = NULL;
}

//---------------------------------------------------------------------------
// ACCESSORS
//---------------------------------------------------------------------------
bool LLViewerParcelOverlay::isOwned(const LLVector3& pos) const
{
    S32 row =    S32(pos.mV[VY] / PARCEL_GRID_STEP_METERS);
    S32 column = S32(pos.mV[VX] / PARCEL_GRID_STEP_METERS);
    return (PARCEL_PUBLIC != ownership(row, column));
}

bool LLViewerParcelOverlay::isOwnedSelf(const LLVector3& pos) const
{
    S32 row =    S32(pos.mV[VY] / PARCEL_GRID_STEP_METERS);
    S32 column = S32(pos.mV[VX] / PARCEL_GRID_STEP_METERS);
    return (PARCEL_SELF == ownership(row, column));
}

bool LLViewerParcelOverlay::isOwnedGroup(const LLVector3& pos) const
{
    S32 row =    S32(pos.mV[VY] / PARCEL_GRID_STEP_METERS);
    S32 column = S32(pos.mV[VX] / PARCEL_GRID_STEP_METERS);
    return (PARCEL_GROUP == ownership(row, column));
}

bool LLViewerParcelOverlay::isOwnedOther(const LLVector3& pos) const
{
    S32 row =    S32(pos.mV[VY] / PARCEL_GRID_STEP_METERS);
    S32 column = S32(pos.mV[VX] / PARCEL_GRID_STEP_METERS);
    U8 overlay = ownership(row, column);
    return (PARCEL_OWNED == overlay || PARCEL_FOR_SALE == overlay);
}

bool LLViewerParcelOverlay::encroachesOwned(const std::vector<LLBBox>& boxes) const
{
    // boxes are expected to already be axis aligned
    for (U32 i = 0; i < boxes.size(); ++i)
    {
        LLVector3 min = boxes[i].getMinAgent();
        LLVector3 max = boxes[i].getMaxAgent();

        S32 left   = S32(llclamp((min.mV[VX] / PARCEL_GRID_STEP_METERS), 0.f, mParcelGridsPerEdge * PARCEL_GRID_STEP_METERS - 1.f));
        S32 right  = S32(llclamp((max.mV[VX] / PARCEL_GRID_STEP_METERS), 0.f, mParcelGridsPerEdge * PARCEL_GRID_STEP_METERS - 1.f));
        S32 top    = S32(llclamp((min.mV[VY] / PARCEL_GRID_STEP_METERS), 0.f, mParcelGridsPerEdge * PARCEL_GRID_STEP_METERS - 1.f));
        S32 bottom = S32(llclamp((max.mV[VY] / PARCEL_GRID_STEP_METERS), 0.f, mParcelGridsPerEdge * PARCEL_GRID_STEP_METERS - 1.f));

        for (S32 row = top; row <= bottom; row++)
        {
            for (S32 column = left; column <= right; column++)
            {
                U8 type = ownership(row, column);
                if ((PARCEL_SELF == type)
                    || (PARCEL_GROUP == type))
                {
                    return true;
                }
            }
        }
    }
    return false;
}
bool LLViewerParcelOverlay::encroachesOnUnowned(const std::vector<LLBBox>& boxes) const
{
    // boxes are expected to already be axis aligned
    for (U32 i = 0; i < boxes.size(); ++i)
    {
        LLVector3 min = boxes[i].getMinAgent();
        LLVector3 max = boxes[i].getMaxAgent();

        S32 left   = S32(llclamp((min.mV[VX] / PARCEL_GRID_STEP_METERS), 0.f, mParcelGridsPerEdge * PARCEL_GRID_STEP_METERS - 1.f));
        S32 right  = S32(llclamp((max.mV[VX] / PARCEL_GRID_STEP_METERS), 0.f, mParcelGridsPerEdge * PARCEL_GRID_STEP_METERS - 1.f));
        S32 top    = S32(llclamp((min.mV[VY] / PARCEL_GRID_STEP_METERS), 0.f, mParcelGridsPerEdge * PARCEL_GRID_STEP_METERS - 1.f));
        S32 bottom = S32(llclamp((max.mV[VY] / PARCEL_GRID_STEP_METERS), 0.f, mParcelGridsPerEdge * PARCEL_GRID_STEP_METERS - 1.f));

        for (S32 row = top; row <= bottom; row++)
        {
            for (S32 column = left; column <= right; column++)
            {
                U8 type = ownership(row, column);
                if ((PARCEL_SELF != type))
                {
                    return true;
                }
            }
        }
    }
    return false;
}

bool LLViewerParcelOverlay::encroachesOnNearbyParcel(const std::vector<LLBBox>& boxes) const
{
    // boxes are expected to already be axis aligned
    for (U32 i = 0; i < boxes.size(); ++i)
    {
        LLVector3 min = boxes[i].getMinAgent();
        LLVector3 max = boxes[i].getMaxAgent();

        // If an object crosses region borders it crosses a parcel
        if (   min.mV[VX] < 0
            || min.mV[VY] < 0
            || max.mV[VX] > mParcelGridsPerEdge * PARCEL_GRID_STEP_METERS
            || max.mV[VY] > mParcelGridsPerEdge * PARCEL_GRID_STEP_METERS)
        {
            return true;
        }

        S32 left   = S32(llclamp((min.mV[VX] / PARCEL_GRID_STEP_METERS), 0.f, mParcelGridsPerEdge * PARCEL_GRID_STEP_METERS - 1.f));
        S32 right  = S32(llclamp((max.mV[VX] / PARCEL_GRID_STEP_METERS), 0.f, mParcelGridsPerEdge * PARCEL_GRID_STEP_METERS - 1.f));
        S32 bottom = S32(llclamp((min.mV[VY] / PARCEL_GRID_STEP_METERS), 0.f, mParcelGridsPerEdge * PARCEL_GRID_STEP_METERS - 1.f));
        S32 top    = S32(llclamp((max.mV[VY] / PARCEL_GRID_STEP_METERS), 0.f, mParcelGridsPerEdge * PARCEL_GRID_STEP_METERS - 1.f));

        const S32 GRIDS_PER_EDGE = mParcelGridsPerEdge;

        for (S32 row = bottom; row <= top; row++)
        {
            for (S32 col = left; col <= right; col++)
            {
                // This is not the rightmost column
                if (col < GRIDS_PER_EDGE-1)
                {
                    U8 east_overlay = mOwnership[row*GRIDS_PER_EDGE+col+1];
                    // If the column to the east of the current one marks
                    // the other parcel's west edge and the box extends
                    // to the west it crosses the parcel border.
                    if ((east_overlay & PARCEL_WEST_LINE) && col < right)
                    {
                        return true;
                    }
                }

                // This is not the topmost column
                if (row < GRIDS_PER_EDGE-1)
                {
                    U8 north_overlay = mOwnership[(row+1)*GRIDS_PER_EDGE+col];
                    // If the row to the north of the current one marks
                    // the other parcel's south edge and the box extends
                    // to the south it crosses the parcel border.
                    if ((north_overlay & PARCEL_SOUTH_LINE) && row < top)
                    {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

bool LLViewerParcelOverlay::isSoundLocal(const LLVector3& pos) const
{
    S32 row =    S32(pos.mV[VY] / PARCEL_GRID_STEP_METERS);
    S32 column = S32(pos.mV[VX] / PARCEL_GRID_STEP_METERS);
    return parcelFlags(row, column, PARCEL_SOUND_LOCAL);
}

U8 LLViewerParcelOverlay::ownership( const LLVector3& pos) const
{
    S32 row =    S32(pos.mV[VY] / PARCEL_GRID_STEP_METERS);
    S32 column = S32(pos.mV[VX] / PARCEL_GRID_STEP_METERS);
    return ownership(row, column);
}

U8 LLViewerParcelOverlay::parcelLineFlags(const LLVector3& pos) const
{
    S32 row = S32(pos.mV[VY] / PARCEL_GRID_STEP_METERS);
    S32 column = S32(pos.mV[VX] / PARCEL_GRID_STEP_METERS);
    return parcelFlags(row, column, PARCEL_WEST_LINE | PARCEL_SOUTH_LINE);
}
U8 LLViewerParcelOverlay::parcelLineFlags(S32 row, S32 col) const
{
    return parcelFlags(row, col, PARCEL_WEST_LINE | PARCEL_SOUTH_LINE);
}

U8 LLViewerParcelOverlay::parcelFlags(S32 row, S32 col, U8 flags) const
{
    if (row >= mParcelGridsPerEdge
        || col >= mParcelGridsPerEdge
        || row < 0
        || col < 0)
    {
        LL_WARNS() << "Attempted to get ownership out of region's overlay, row: " << row << " col: " << col << LL_ENDL;
        return flags;
    }
    return mOwnership[row * mParcelGridsPerEdge + col] & flags;
}

F32 LLViewerParcelOverlay::getOwnedRatio() const
{
    S32 size = mParcelGridsPerEdge * mParcelGridsPerEdge;
    S32 total = 0;

    for (S32 i = 0; i < size; i++)
    {
        if ((mOwnership[i] & PARCEL_COLOR_MASK) != PARCEL_PUBLIC)
        {
            total++;
        }
    }

    return (F32)total / (F32)size;
}

//---------------------------------------------------------------------------
// MANIPULATORS
//---------------------------------------------------------------------------

// Color tables for owned land
// Available = index 0
// Other     = index 1
// Group     = index 2
// Self      = index 3

// Make sure the texture colors match the ownership data.
// Note: Assumes that the ownership array and
void LLViewerParcelOverlay::updateOverlayTexture()
{
    if (mOverlayTextureIdx < 0)
    {
        if (!mDirty)
            return;
        mOverlayTextureIdx = 0;
    }

    const LLColor4U avail = sAvailColor.get();
    const LLColor4U owned = sOwnedColor.get();
    const LLColor4U group = sGroupColor.get();
    const LLColor4U self  = sSelfColor.get();
    const LLColor4U for_sale = sForSaleColor.get();
    const LLColor4U auction = sAuctionColor.get();

    // Create the base texture.
    U8* raw = mImageRaw->getData();
    const S32 COUNT = mParcelGridsPerEdge * mParcelGridsPerEdge;
    S32 max = mOverlayTextureIdx + mParcelGridsPerEdge;
    if (max > COUNT) max = COUNT;
    S32 pixel_index = mOverlayTextureIdx * OVERLAY_IMG_COMPONENTS;
    S32 i;
    for (i = mOverlayTextureIdx; i < max; i++)
    {
        U8 ownership = mOwnership[i];

        U8 r,g,b,a;

        // Color stored in low three bits
        switch (ownership & 0x7)
        {
        case PARCEL_PUBLIC:
            r = avail.mV[VRED];
            g = avail.mV[VGREEN];
            b = avail.mV[VBLUE];
            a = avail.mV[VALPHA];
            break;
        case PARCEL_OWNED:
            r = owned.mV[VRED];
            g = owned.mV[VGREEN];
            b = owned.mV[VBLUE];
            a = owned.mV[VALPHA];
            break;
        case PARCEL_GROUP:
            r = group.mV[VRED];
            g = group.mV[VGREEN];
            b = group.mV[VBLUE];
            a = group.mV[VALPHA];
            break;
        case PARCEL_SELF:
            r = self.mV[VRED];
            g = self.mV[VGREEN];
            b = self.mV[VBLUE];
            a = self.mV[VALPHA];
            break;
        case PARCEL_FOR_SALE:
            r = for_sale.mV[VRED];
            g = for_sale.mV[VGREEN];
            b = for_sale.mV[VBLUE];
            a = for_sale.mV[VALPHA];
            break;
        case PARCEL_AUCTION:
            r = auction.mV[VRED];
            g = auction.mV[VGREEN];
            b = auction.mV[VBLUE];
            a = auction.mV[VALPHA];
            break;
        default:
            r = self.mV[VRED];
            g = self.mV[VGREEN];
            b = self.mV[VBLUE];
            a = self.mV[VALPHA];
            break;
        }

        raw[pixel_index + VRED]   = (U8)r;
        raw[pixel_index + VGREEN] = (U8)g;
        raw[pixel_index + VBLUE]  = (U8)b;
        raw[pixel_index + VALPHA] = (U8)a;

        pixel_index += OVERLAY_IMG_COMPONENTS;
    }

    // Copy data into GL texture from raw data
    if (i >= COUNT)
    {
        mTexture->setFromRaw(0, mImageRaw);
        mTexture->setSubImage(mImageRaw, 0, 0, mParcelGridsPerEdge, mParcelGridsPerEdge);
        mOverlayTextureIdx = -1;
    }
    else
    {
        mOverlayTextureIdx = i;
    }
}

void LLViewerParcelOverlay::uncompressLandOverlay(S32 chunk, U8* packed_overlay)
{
    // Unpack the message data into the ownership array
    S32 size = mParcelGridsPerEdge * mParcelGridsPerEdge;
    // Always as many cells as in a quarter of a 256 m region: OpenSim's larger regions send more
    // pieces, not larger ones.
    constexpr S32 CELLS_256 = (S32)(REGION_WIDTH_METERS / PARCEL_GRID_STEP_METERS);
    constexpr S32 chunk_size = CELLS_256 * CELLS_256 / PARCEL_OVERLAY_CHUNKS;

    // Never past the end of the overlay.
    if (chunk < 0 || chunk >= size / chunk_size || !packed_overlay)
    {
        LL_WARNS_ONCE("ParcelOverlay") << "Ignoring parcel overlay chunk " << chunk
            << " of a " << mRegion->getWidth() << " m region" << LL_ENDL;
        return;
    }

    memcpy(mOwnership + chunk*chunk_size, packed_overlay, chunk_size);      /*Flawfinder: ignore*/

    // Force property lines and overlay texture to update
    setDirty();
}

void LLViewerParcelOverlay::updatePropertyLines()
{
    static LLCachedControl<bool> show(gSavedSettings, "ShowPropertyLines");

    if (!show)
        return;

    LLColor4U colors[PARCEL_COLOR_MASK + 1];
    colors[PARCEL_SELF] = sSelfColor.get();
    colors[PARCEL_OWNED] = sOwnedColor.get();
    colors[PARCEL_GROUP] = sGroupColor.get();
    colors[PARCEL_FOR_SALE] = sForSaleColor.get();
    colors[PARCEL_AUCTION] = sAuctionColor.get();

    mEdges.clear();
    mTriColors[0] = colors[PARCEL_SELF];
    mTriColors[1] = colors[PARCEL_GROUP];
    mTriColors[2] = colors[PARCEL_OWNED];
    mTriColors[3] = colors[PARCEL_FOR_SALE];
    mTriColors[4] = colors[PARCEL_AUCTION];

    constexpr F32 GRID_STEP = PARCEL_GRID_STEP_METERS;
    const S32 GRIDS_PER_EDGE = mParcelGridsPerEdge;

    for (S32 row = 0; row < GRIDS_PER_EDGE; row++)
    {
        for (S32 col = 0; col < GRIDS_PER_EDGE; col++)
        {
            U8 overlay = mOwnership[row*GRIDS_PER_EDGE+col];
            S32 colorIndex = overlay & PARCEL_COLOR_MASK;
            U8 bucket = 0;
            switch(colorIndex)
            {
            case PARCEL_SELF:     bucket = 0; break;
            case PARCEL_GROUP:    bucket = 1; break;
            case PARCEL_OWNED:    bucket = 2; break;
            case PARCEL_FOR_SALE: bucket = 3; break;
            case PARCEL_AUCTION:  bucket = 4; break;
            default:
                continue;
            }

            const LLColor4U& color = colors[colorIndex];

            F32 left = col*GRID_STEP;
            F32 right = left+GRID_STEP;

            F32 bottom = row*GRID_STEP;
            F32 top = bottom+GRID_STEP;

            // West edge
            if (overlay & PARCEL_WEST_LINE)
            {
                addPropertyLine(left, bottom, 0, 1, LINE_WIDTH, 0, color, bucket);
            }

            // East edge
            if (col == GRIDS_PER_EDGE - 1 || mOwnership[row * GRIDS_PER_EDGE + col + 1] & PARCEL_WEST_LINE)
            {
                addPropertyLine(right, bottom, 0, 1, -LINE_WIDTH, 0, color, bucket);
            }

            // South edge
            if (overlay & PARCEL_SOUTH_LINE)
            {
                addPropertyLine(left, bottom, 1, 0, 0, LINE_WIDTH, color, bucket);
            }

            // North edge
            if (row == GRIDS_PER_EDGE - 1 || mOwnership[(row + 1) * GRIDS_PER_EDGE + col] & PARCEL_SOUTH_LINE)
            {
                addPropertyLine(left, top, 1, 0, 0, -LINE_WIDTH, color, bucket);
            }
        }
    }

    // Pre-triangulate static edges for the default above-water case right away.
    const bool render_water = gPipeline.hasRenderType(LLPipeline::RENDER_TYPE_WATER);
    const F32 water_z = render_water ? mRegion->getLand().getWaterHeight() + 0.01f : 0.f;
    mTriDirty = true;
    rebuildPropertyLineTris(true, water_z);

    // Everything's clean now
    mDirty = false;
}

void LLViewerParcelOverlay::rebuildPropertyLineTris(bool clamp_water, F32 water_z)
{
    size_t counts[kNumColorBuckets] = {};
    for (const Edge& edge : mEdges)
    {
        if (edge.vertices.size() >= 3 && edge.color_bucket < kNumColorBuckets)
        {
            counts[edge.color_bucket] += (edge.vertices.size() - 2) * 3;
        }
    }
    for (size_t b = 0; b < kNumColorBuckets; ++b)
    {
        mTriBuckets[b].clear();
        mTriBuckets[b].reserve(counts[b]);
    }

    auto clampV = [clamp_water, water_z](const LLVector3& v) -> LLVector3
    {
        if (!clamp_water || v.mV[VZ] >= water_z) return v;
        return LLVector3(v.mV[VX], v.mV[VY], water_z);
    };

    for (const Edge& edge : mEdges)
    {
        const size_t n = edge.vertices.size();
        if (n < 3 || edge.color_bucket >= kNumColorBuckets) continue;
        std::vector<LLVector3>& out = mTriBuckets[edge.color_bucket];
        for (size_t k = 2; k < n; ++k)
        {
            if ((k & 1u) == 0u)
            {
                out.push_back(clampV(edge.vertices[k - 2]));
                out.push_back(clampV(edge.vertices[k - 1]));
                out.push_back(clampV(edge.vertices[k]));
            }
            else
            {
                out.push_back(clampV(edge.vertices[k - 1]));
                out.push_back(clampV(edge.vertices[k - 2]));
                out.push_back(clampV(edge.vertices[k]));
            }
        }
    }

    mTriDirty = false;
    mTriClampWater = clamp_water;
    mTriWaterZ = water_z;
}

void LLViewerParcelOverlay::addPropertyLine(F32 start_x, F32 start_y, F32 dx, F32 dy, F32 tick_dx, F32 tick_dy, const LLColor4U& color, U8 color_bucket)
{
    LLSurface& land = mRegion->getLand();
    F32 water_z = land.getWaterHeight();

    mEdges.resize(mEdges.size() + 1);
    Edge& edge = mEdges.back();
    edge.color = color;
    edge.color_bucket = color_bucket;

    F32 outside_x = start_x;
    F32 outside_y = start_y;
    F32 outside_z = 0.f;
    F32 inside_x  = start_x + tick_dx;
    F32 inside_y  = start_y + tick_dy;
    F32 inside_z  = 0.f;

    auto split = [&](const LLVector3& start, F32 x, F32 y, F32 z, F32 part)
        {
            F32 new_x = start.mV[VX] + (x - start.mV[VX]) * part;
            F32 new_y = start.mV[VY] + (y - start.mV[VY]) * part;
            F32 new_z = start.mV[VZ] + (z - start.mV[VZ]) * part;
            edge.vertices.emplace_back(new_x, new_y, new_z);
        };

    auto checkForSplit = [&]()
        {
            const LLVector3& last_outside = edge.vertices.back();
            F32 z0 = last_outside.mV[VZ];
            F32 z1 = outside_z;
            if ((z0 >= water_z && z1 >= water_z) || (z0 < water_z && z1 < water_z))
                return;
            F32 part = (water_z - z0) / (z1 - z0);
            const LLVector3& last_inside = edge.vertices[edge.vertices.size() - 2];
            split(last_inside, inside_x, inside_y, inside_z, part);
            split(last_outside, outside_x, outside_y, outside_z, part);
        };

    // First part, only one vertex
    outside_z = land.resolveHeightRegion( outside_x, outside_y );

    edge.vertices.emplace_back(outside_x, outside_y, outside_z);

    inside_x += dx * LINE_WIDTH;
    inside_y += dy * LINE_WIDTH;

    outside_x += dx * LINE_WIDTH;
    outside_y += dy * LINE_WIDTH;

    // Then the "actual edge"
    inside_z = land.resolveHeightRegion( inside_x, inside_y );
    outside_z = land.resolveHeightRegion( outside_x, outside_y );

    edge.vertices.emplace_back(inside_x, inside_y, inside_z);
    edge.vertices.emplace_back(outside_x, outside_y, outside_z);

    inside_x += dx * (dx - LINE_WIDTH);
    inside_y += dy * (dy - LINE_WIDTH);

    outside_x += dx * (dx - LINE_WIDTH);
    outside_y += dy * (dy - LINE_WIDTH);

    // Middle part, full width
    constexpr S32 GRID_STEP = (S32)PARCEL_GRID_STEP_METERS;
    for (S32 i = 1; i < GRID_STEP; i++)
    {
        inside_z = land.resolveHeightRegion( inside_x, inside_y );
        outside_z = land.resolveHeightRegion( outside_x, outside_y );

        checkForSplit();

        edge.vertices.emplace_back(inside_x, inside_y, inside_z);
        edge.vertices.emplace_back(outside_x, outside_y, outside_z);

        inside_x += dx;
        inside_y += dy;

        outside_x += dx;
        outside_y += dy;
    }

    // Extra buffer for edge
    inside_x -= dx * LINE_WIDTH;
    inside_y -= dy * LINE_WIDTH;

    outside_x -= dx * LINE_WIDTH;
    outside_y -= dy * LINE_WIDTH;

    inside_z = land.resolveHeightRegion( inside_x, inside_y );
    outside_z = land.resolveHeightRegion( outside_x, outside_y );

    checkForSplit();

    edge.vertices.emplace_back(inside_x, inside_y, inside_z);
    edge.vertices.emplace_back(outside_x, outside_y, outside_z);

    outside_x += dx * LINE_WIDTH;
    outside_y += dy * LINE_WIDTH;

    // Last edge is not drawn to the edge
    outside_z = land.resolveHeightRegion( outside_x, outside_y );

    edge.vertices.emplace_back(outside_x, outside_y, outside_z);
}

void LLViewerParcelOverlay::setDirty()
{
    mDirty = true;
}

void LLViewerParcelOverlay::updateGL()
{
    LL_PROFILE_ZONE_SCOPED;
    updateOverlayTexture();
}

void LLViewerParcelOverlay::idleUpdate(bool force_update)
{
    if (mOverlayTextureIdx >= 0 && (!(mDirty && force_update)))
    {
        // We are in the middle of updating the overlay texture
        gPipeline.markGLRebuild(this);
        return;
    }
    // Only if we're dirty and it's been a while since the last update.
    if (mDirty)
    {
        if (force_update || mTimeSinceLastUpdate.getElapsedTimeF32() > 4.0f)
        {
            updateOverlayTexture();
            updatePropertyLines();
            if (mUpdateSignal)
                (*mUpdateSignal)(mRegion);
            mTimeSinceLastUpdate.reset();
        }
    }
}

void LLViewerParcelOverlay::renderPropertyLines()
{
    static LLCachedControl<bool> show(gSavedSettings, "ShowPropertyLines");

    if (!show || mEdges.empty())
        return;

    constexpr F32 PROPERTY_LINE_CLIP_DIST_SQUARED = 256.f * 256.f;
    const F32 region_w = (F32)mParcelGridsPerEdge * PARCEL_GRID_STEP_METERS;
    LLVector3 camera_region = mRegion->getPosRegionFromGlobal( gAgentCamera.getCameraPositionGlobal() );
    {
        const F32 cx = llclamp(camera_region.mV[VX], 0.f, region_w);
        const F32 cy = llclamp(camera_region.mV[VY], 0.f, region_w);
        const F32 dx = camera_region.mV[VX] - cx;
        const F32 dy = camera_region.mV[VY] - cy;
        if (dx * dx + dy * dy > PROPERTY_LINE_CLIP_DIST_SQUARED)
        {
            return;
        }
    }

    LLSurface& land = mRegion->getLand();

    bool render_water = gPipeline.hasRenderType(LLPipeline::RENDER_TYPE_WATER);
    F32 water_z = render_water ? land.getWaterHeight() + 0.01f : 0.f;

    LLRender::UIScope gls_ui; // called from pipeline
    gGL.getTexUnit(0)->unbind(LLTexUnit::TT_TEXTURE);
    LLRender::DepthScope mDepthTest(true);

    // Find camera height off the ground (not from zero)
    F32 ground_height_at_camera = land.resolveHeightGlobal( gAgentCamera.getCameraPositionGlobal() );
    F32 camera_z = LLViewerCamera::getInstance()->getOrigin().mV[VZ];
    F32 camera_height = camera_z - ground_height_at_camera;

    camera_height = llclamp(camera_height, 0.f, 100.f);

    // Pull lines toward camera by 1 cm per meter off the ground.
    const LLVector3& CAMERA_AT = LLViewerCamera::getInstance()->getAtAxis();
    F32 pull_toward_camera_scale = 0.01f * camera_height;
    LLVector3 pull_toward_camera = CAMERA_AT;
    pull_toward_camera *= -pull_toward_camera_scale;

    // Always fudge a little vertically.
    pull_toward_camera.mV[VZ] += 0.01f;

    gGL.matrixMode(LLRender::MM_MODELVIEW);
    gGL.pushMatrix();

    // Move to appropriate region coords
    LLVector3 origin = mRegion->getOriginAgent();
    gGL.translatef(origin.mV[VX], origin.mV[VY], origin.mV[VZ]);

    gGL.translatef(pull_toward_camera.mV[VX], pull_toward_camera.mV[VY],
        pull_toward_camera.mV[VZ]);

    bool render_hidden = LLSelectMgr::sRenderHiddenSelections && SLBuildMode::isOpen();
    const bool clamp_water = !render_hidden && camera_z >= water_z;

    if (mTriDirty || mTriClampWater != clamp_water || (clamp_water && mTriWaterZ != water_z))
    {
        rebuildPropertyLineTris(clamp_water, water_z);
    }

    // Submit ONE batched TRIANGLES call for the whole region instead of 1,000+ per-edge TRIANGLE_STRIP calls.
    gGL.begin(LLRender::TRIANGLES);
    for (size_t b = 0; b < kNumColorBuckets; ++b)
    {
        const std::vector<LLVector3>& verts = mTriBuckets[b];
        if (verts.empty()) continue;
        gGL.color4ubv(mTriColors[b].mV);
        for (const LLVector3& v : verts)
        {
            gGL.vertex3fv(v.mV);
        }
    }
    gGL.end();

    if (render_hidden)
    {
        LLRender::DepthScope depth(true, false, LLDepthFunc::GREATER);
        gGL.begin(LLRender::TRIANGLES);
        for (size_t b = 0; b < kNumColorBuckets; ++b)
        {
            const std::vector<LLVector3>& verts = mTriBuckets[b];
            if (verts.empty()) continue;
            LLColor4U color = mTriColors[b];
            color.mV[VALPHA] /= 4;
            gGL.color4ubv(color.mV);
            for (const LLVector3& v : verts)
            {
                gGL.vertex3fv(v.mV);
            }
        }
        gGL.end();
    }

    gGL.popMatrix();
}

// Draw half of a single cell (no fill) in a grid drawn from left to right and from bottom to top
void grid_2d_part_lines(const F32 left, const F32 top, const F32 right, const F32 bottom, bool has_left, bool has_bottom)
{
    gGL.begin(LLRender::LINES);

    if (has_left)
    {
        gGL.vertex2f(left, bottom);
        gGL.vertex2f(left, top);
    }
    if (has_bottom)
    {
        gGL.vertex2f(left, bottom);
        gGL.vertex2f(right, bottom);
    }

    gGL.end();
}

void LLViewerParcelOverlay::renderPropertyLinesOnMinimap(F32 scale_pixels_per_meter, const F32* parcel_outline_color)
{
    static LLCachedControl<bool> show(gSavedSettings, "MiniMapShowPropertyLines");

    if (!mOwnership || !show)
    {
        return;
    }

    LLVector3 origin_agent     = mRegion->getOriginAgent();
    LLVector3 rel_region_pos   = origin_agent - gAgentCamera.getCameraPositionAgent();
    F32       region_left      = rel_region_pos.mV[VX] * scale_pixels_per_meter;
    F32       region_bottom    = rel_region_pos.mV[VY] * scale_pixels_per_meter;
    F32       map_parcel_width = PARCEL_GRID_STEP_METERS * scale_pixels_per_meter;
    const S32 GRIDS_PER_EDGE   = mParcelGridsPerEdge;

    gGL.getTexUnit(0)->unbind(LLTexUnit::TT_TEXTURE);
    gGL.setLineWidth(1.0f);
    gGL.color4fv(parcel_outline_color);
    for (S32 i = 0; i <= GRIDS_PER_EDGE; i++)
    {
        const F32 bottom = region_bottom + (i * map_parcel_width);
        const F32 top    = bottom + map_parcel_width;
        for (S32 j = 0; j <= GRIDS_PER_EDGE; j++)
        {
            const F32  left               = region_left + (j * map_parcel_width);
            const F32  right              = left + map_parcel_width;
            const bool is_region_boundary = i == GRIDS_PER_EDGE || j == GRIDS_PER_EDGE;
            const U8   overlay            = is_region_boundary ? 0 : mOwnership[(i * GRIDS_PER_EDGE) + j];
            // The property line vertices are three-dimensional, but here we only care about the x and y coordinates, as we are drawing on a
            // 2D map
            const bool has_left   = i != GRIDS_PER_EDGE && (j == GRIDS_PER_EDGE || (overlay & PARCEL_WEST_LINE));
            const bool has_bottom = j != GRIDS_PER_EDGE && (i == GRIDS_PER_EDGE || (overlay & PARCEL_SOUTH_LINE));
            grid_2d_part_lines(left, top, right, bottom, has_left, has_bottom);
        }
    }
}

boost::signals2::connection LLViewerParcelOverlay::setUpdateCallback(const update_signal_t::slot_type& cb)
{
    if (!mUpdateSignal)
        mUpdateSignal = new update_signal_t();
    return mUpdateSignal->connect(cb);
}
