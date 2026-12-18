/**
 * @file llfloaterdlsssetup.h
 * @brief In-viewer NVIDIA DLSS Easy Setup modal dialog (Classic XUI + New RmlUI).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors.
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
 * $/LicenseInfo$
 */

#pragma once

#include "llfloater.h"

#include <array>
#include <memory>
#include <string>

class LLButton;
class LLCheckBoxCtrl;
class LLProgressBar;
class LLTextEditor;

namespace dlsssetup
{
struct FlowState;
}

class LLFloaterDlssSetup : public LLFloater
{
public:
    explicit LLFloaterDlssSetup(const LLSD& key);
    ~LLFloaterDlssSetup() override;

    // Opens the native New RmlUI modal card when active, else the Classic XUI floater.
    static void showSetup();

    bool postBuild() override;
    void onOpen(const LLSD& key) override;
    void draw() override;
    void onClose(bool app_quitting) override;

private:
    static bool showOnNewUI();

    void syncWidgets();
    void onLicenseToggle();
    void onSlotButton(size_t slot);

    std::unique_ptr<dlsssetup::FlowState> mFlow;
    LLTextEditor*                         mMessage      = nullptr;
    LLProgressBar*                        mProgress     = nullptr;
    LLCheckBoxCtrl*                       mLicenseCheck = nullptr;
    std::array<LLButton*, 4>              mButtons      = { nullptr, nullptr, nullptr, nullptr };
    std::array<int, 4>                    mSlotActions  = { 0, 0, 0, 0 };
    std::string                           mLastTitle;
    std::string                           mLastMessage;
    int                                   mLastStep     = -1;
};
