/**
 * @file llvkframegendlss.h
 * @brief Frame generation's DLSS generator (#1517, #1544): DLSS Frame Generation through the DLSS add-on
 *        (LLVKNeuralRecon's fg* calls), behind LLVKFrameGenGenerator. The only file that calls them, and
 *        the only place the renderer's camera becomes the add-on's (toEval).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 * $/LicenseInfo$
 */

#ifndef LL_LLVKFRAMEGENDLSS_H
#define LL_LLVKFRAMEGENDLSS_H

#include "llvkframegengenerator.h"
#include "llvkneuralrecon.h"   // LLVKNeuralRecon::FgEval (no add-on ABI in it)

class LLVKFrameGenDlss final : public LLVKFrameGenGenerator
{
public:
    llfg::Generator kind() const override { return llfg::Generator::Dlss; }
    // The add-on's own block (llfg::addonBlock), then the GPU's answer (llfg::capsBlock).
    llfg::Block init(VkDeviceContext& dev, llfg::GeneratorCaps& caps, std::string& detail, std::string& log) override;
    // The add-on's feature is made for the display size and the colour format; the render size, the scratch
    // format and the slot count do not matter to it.
    bool fits(const llfg::GenSize& size) const override
    {
        return mReady && size.displayW == mW && size.displayH == mH && size.colorFormat == mFormat;
    }
    bool prepare(VkDeviceContext& dev, const llfg::GenSize& size, std::string& err) override;
    bool needsDilatedInputs() const override { return true; }
    uint64_t imageBytes(const llfg::GenSize&) const override { return 0; }   // (the add-on's own, not ours to admit)
    bool evaluate(VkCommandBuffer cmd, uint32_t slot, const llfg::GenInputs& in, uint32_t index, uint32_t count,
                  std::string& err) override;
    void release(VkDeviceContext& dev) override;

    // The add-on's evaluate inputs for a rendered frame (pure). Matrices: the DLSS-FG guide's "float[4][4] in
    // row-major order (assuming post-multiplication)" is the row-vector convention (v * M): its bytes are
    // glm's column-major, column-vector bytes as they are, so they are copied, never transposed; Vulkan's
    // clip-Y flip is undone (S_Y = diag(1, -1, 1, 1): viewToClip = S_Y * P_vk, clipToPrevClip = S_Y * R_vk * S_Y,
    // and their inverses) so DLSS-G gets Y-up clip space (+1 top, -1 bottom). Motion: the guide wants PIXELS
    // of the motion resource; MotionUnits::UvPrevMinusCur times the render size is that. Jitter: the camera's,
    // with the sign the upscaler applied, as the CLIP-SPACE offset the DLSS-FG header and parameter reference
    // ask for (Y-up: 2 jx / rw, -2 jy / rh), not the render pixels the DLSS SR evaluate takes. in.debug is
    // RenderVKFrameGenConventionDebug (llfg::dlssconv; in-world A/B): transposed matrices, motion scale 1,
    // Vulkan's Y-down clip space, jitter in pixels / none / Y down, a left-handed view space (+Z forward) and a
    // mirrored (left-handed) world for the camera's position and axes (the 3x3 input dilation bits are the host
    // pass's, LLVulkanContext's recordFrameGenInputs).
    static LLVKNeuralRecon::FgEval toEval(const llfg::GenInputs& in);

private:
    bool mMade = false;    // a create was recorded (released even after a refusal: the add-on may hold a part)
    bool mReady = false;   // ... and accepted
    uint32_t mW = 0, mH = 0;
    VkFormat mFormat = VK_FORMAT_UNDEFINED;
};

#endif // LL_LLVKFRAMEGENDLSS_H
