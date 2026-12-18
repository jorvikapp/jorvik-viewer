/**
 * @file llfloaterdlsssetup.cpp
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

#include "llviewerprecompiledheaders.h"

#include "llfloaterdlsssetup.h"

#include "llappviewer.h"
#include "llbutton.h"
#include "llcheckboxctrl.h"
#include "llclipboard.h"
#include "lldlssinstaller.h"
#include "llfloaterreg.h"
#include "llprogressbar.h"
#include "lltexteditor.h"
#include "llweb.h"
#include "ssnewuiconfirm.h"
#include "vkgfx/llvulkancontext.h"

#include <algorithm>
#include <vector>

namespace dlsssetup
{
enum class Step : int
{
    PrereqMissing = 0,
    License,
    Progress,
    Done,
    Failed
};

enum class Action : int
{
    None = 0,
    CopyCommand,
    OpenGuide,
    CheckAgain,
    ViewLicense,
    Install,
    CancelInstall,
    RestartNow,
    RestartLater,
    TryAgain,
    Close
};

struct ButtonSpec
{
    std::string label;
    Action      action      = Action::None;
    bool        primary     = false;
    bool        cancel      = false;
    bool        needsToggle = false;
};

struct ViewModel
{
    std::string             title;
    std::string             message;
    bool                    hasProgress = false;
    float                   progress    = 0.0f;
    bool                    hasToggle   = false;
    std::string             toggleLabel;
    std::vector<ButtonSpec> buttons;
};

struct FlowState
{
    Step                          step            = Step::PrereqMissing;
    LLDlssInstaller::PrereqReport prereq          = {};
    bool                          licenseAccepted = false;
    bool                          commandCopied   = false;
    bool                          cancelPending   = false;
    std::vector<Action>           cardActions;

    void runPrereqCheck()
    {
        prereq          = LLDlssInstaller::instance().checkPrerequisites();
        commandCopied   = false;
        cancelPending   = false;
        licenseAccepted = false;
        step            = (prereq.status == LLDlssInstaller::PrereqStatus::Ready)
                            ? Step::License
                            : Step::PrereqMissing;
    }

    void enterInitial()
    {
        const LLDlssInstaller::Snapshot snap = LLDlssInstaller::instance().snapshot();
        if (snap.active())
        {
            step          = Step::Progress;
            cancelPending = false;
        }
        else if (snap.phase == LLDlssInstaller::Phase::Done)
        {
            step = Step::Done;
        }
        else if (snap.phase == LLDlssInstaller::Phase::Failed || snap.phase == LLDlssInstaller::Phase::Cancelled)
        {
            step = Step::Failed;
        }
        else
        {
            runPrereqCheck();
        }
    }

    void pollInstaller()
    {
        const LLDlssInstaller::Snapshot snap = LLDlssInstaller::instance().snapshot();
        if (step == Step::Progress)
        {
            if (snap.phase == LLDlssInstaller::Phase::Done)
            {
                cancelPending = false;
                step          = Step::Done;
            }
            else if (snap.phase == LLDlssInstaller::Phase::Failed || snap.phase == LLDlssInstaller::Phase::Cancelled)
            {
                cancelPending = false;
                step          = Step::Failed;
            }
            else if (snap.phase == LLDlssInstaller::Phase::Idle)
            {
                runPrereqCheck();
            }
        }
        else if (snap.active())
        {
            cancelPending = false;
            step          = Step::Progress;
        }
    }

    ViewModel buildView() const
    {
        ViewModel                       vm;
        const LLDlssInstaller::Snapshot snap = LLDlssInstaller::instance().snapshot();

        switch (step)
        {
        case Step::PrereqMissing:
        {
            vm.title   = "Set Up NVIDIA DLSS";
            vm.message = prereq.missingSummary.empty()
                             ? "Required build tools were not found on this system."
                             : prereq.missingSummary;
            if (!prereq.installCommand.empty())
            {
                vm.message += "\n\nInstall command:\n" + prereq.installCommand;
                if (commandCopied)
                {
                    vm.message += "\n\nCopied command to clipboard.";
                }
                vm.buttons.push_back({ "Copy Command", Action::CopyCommand, false, false, false });
            }
            vm.buttons.push_back({ "Open Guide", Action::OpenGuide, false, false, false });
            vm.buttons.push_back({ "Close", Action::Close, false, true, false });
            vm.buttons.push_back({ "Check Again", Action::CheckAgain, true, false, false });
            break;
        }

        case Step::License:
        {
            bool isUpdate = false;
            LLDlssInstaller::shouldOfferButton(isUpdate);
            vm.title = isUpdate ? "Update NVIDIA DLSS" : "Set Up NVIDIA DLSS";

            const std::string targetDir = prereq.targetDir.empty()
                                              ? LLDlssInstaller::defaultInstallDir()
                                              : prereq.targetDir;
            vm.message = "Slipstream will download NVIDIA DLSS SDK " + std::string(lldlss::kPinnedSdkVersion)
                         + " directly from github.com/NVIDIA/DLSS "
                         "and compile Slipstream's open-source shim locally into:\n"
                         + targetDir;

            const uint32_t driverMajor = LLVulkanContext::instance().dlssDriverMajor();
            if (driverMajor > 0 && driverMajor < 580)
            {
                vm.message += "\n\nNote: Your NVIDIA driver (" + std::to_string(driverMajor)
                              + ") is older than 580. NVIDIA driver 580 or newer is recommended for current DLSS models.";
            }

            vm.message += "\n\nA viewer restart is required afterward to enable DLSS.";
            vm.hasToggle   = true;
            vm.toggleLabel = "I have read and accept the NVIDIA DLSS SDK License";
            vm.buttons.push_back({ "View License", Action::ViewLicense, false, false, false });
            vm.buttons.push_back({ "Cancel", Action::Close, false, true, false });
            vm.buttons.push_back({ "Install DLSS", Action::Install, true, false, true });
            break;
        }

        case Step::Progress:
        {
            vm.title = "Installing NVIDIA DLSS";
            if (cancelPending)
            {
                vm.message = "Cancelling installation...";
            }
            else
            {
                vm.message = snap.statusText.empty() ? "Preparing DLSS installation..." : snap.statusText;
                if (!snap.detailText.empty())
                {
                    vm.message += "\n\n" + snap.detailText;
                }
            }
            vm.hasProgress = true;
            vm.progress    = std::clamp(snap.progress, 0.0f, 1.0f);
            vm.buttons.push_back({ "Cancel", Action::CancelInstall, false, true, false });
            break;
        }

        case Step::Done:
        {
            vm.title = "NVIDIA DLSS Ready";
            if (!snap.installedVersion.empty())
            {
                vm.message = "NVIDIA DLSS (" + snap.installedVersion
                             + ") is installed and ready. Restart Slipstream to enable DLSS.";
            }
            else
            {
                vm.message = "NVIDIA DLSS is installed and ready. Restart Slipstream to enable DLSS.";
            }
            vm.buttons.push_back({ "Restart Later", Action::RestartLater, false, true, false });
            vm.buttons.push_back({ "Restart Now", Action::RestartNow, true, false, false });
            break;
        }

        case Step::Failed:
        {
            const bool cancelled = (snap.phase == LLDlssInstaller::Phase::Cancelled);
            vm.title             = cancelled ? "DLSS Setup Cancelled" : "DLSS Setup Failed";
            vm.message           = snap.statusText.empty()
                                       ? (cancelled ? "DLSS installation was cancelled." : "DLSS installation failed.")
                                       : snap.statusText;
            if (!snap.detailText.empty())
            {
                vm.message += "\n\n" + snap.detailText;
            }
            vm.buttons.push_back({ "Open Guide", Action::OpenGuide, false, false, false });
            vm.buttons.push_back({ "Close", Action::Close, false, true, false });
            vm.buttons.push_back({ "Try Again", Action::TryAgain, true, false, false });
            break;
        }
        }

        return vm;
    }

    // Returns true when the dialog should close.
    bool handleAction(Action action)
    {
        switch (action)
        {
        case Action::CopyCommand:
            if (!prereq.installCommand.empty())
            {
                const LLWString wide = utf8str_to_wstring(prereq.installCommand);
                LLClipboard::instance().copyToClipboard(wide, 0, S32(wide.length()));
                commandCopied = true;
            }
            return false;

        case Action::OpenGuide:
            LLWeb::loadURL(LLDlssInstaller::wikiUrl());
            return false;

        case Action::CheckAgain:
            runPrereqCheck();
            return false;

        case Action::ViewLicense:
            LLWeb::loadURL(LLDlssInstaller::licenseUrl());
            return false;

        case Action::Install:
            if (!licenseAccepted)
            {
                return false;
            }
            cancelPending = false;
            LLDlssInstaller::instance().startInstall();
            step = Step::Progress;
            pollInstaller();
            return false;

        case Action::CancelInstall:
            if (!cancelPending)
            {
                cancelPending = true;
                LLDlssInstaller::instance().cancel();
            }
            return false;

        case Action::RestartNow:
            LLDlssInstaller::instance().reset();
            LLAppViewer::instance()->requestRelaunch({}, "to enable DLSS", true);
            return true;

        case Action::RestartLater:
            LLDlssInstaller::instance().reset();
            return true;

        case Action::TryAgain:
            LLDlssInstaller::instance().reset();
            runPrereqCheck();
            return false;

        case Action::Close:
        {
            const LLDlssInstaller::Snapshot snap = LLDlssInstaller::instance().snapshot();
            if (!snap.active())
            {
                LLDlssInstaller::instance().reset();
            }
            return true;
        }

        case Action::None:
        default:
            return false;
        }
    }

    void populateCard(SSNewUIConfirm::Card& card)
    {
        const ViewModel vm = buildView();
        card.title         = vm.title;
        card.message       = vm.message;
        card.hasProgress   = vm.hasProgress;
        card.progress      = vm.progress;
        card.hasToggle     = vm.hasToggle;
        card.toggle        = vm.hasToggle ? licenseAccepted : false;
        card.toggleOwnRow  = vm.hasToggle;
        card.toggleLabel   = vm.toggleLabel;
        card.buttons.clear();
        cardActions.clear();
        for (const ButtonSpec& b : vm.buttons)
        {
            SSNewUIConfirm::Card::Button cb;
            cb.label       = b.label;
            cb.primary     = b.primary;
            cb.cancel      = b.cancel;
            cb.needsToggle = b.needsToggle;
            card.buttons.push_back(std::move(cb));
            cardActions.push_back(b.action);
        }
    }
};
} // namespace dlsssetup

namespace
{
std::weak_ptr<SSNewUIConfirm::Card> gActiveNewUICard;
} // namespace

LLFloaterDlssSetup::LLFloaterDlssSetup(const LLSD& key)
    : LLFloater(key)
    , mFlow(std::make_unique<dlsssetup::FlowState>())
{
}

LLFloaterDlssSetup::~LLFloaterDlssSetup() = default;

// static
void LLFloaterDlssSetup::showSetup()
{
    if (showOnNewUI())
    {
        return;
    }
    if (LLFloaterDlssSetup* floater = LLFloaterReg::showTypedInstance<LLFloaterDlssSetup>("dlss_setup"))
    {
        floater->setFocus(true);
    }
}

// static
bool LLFloaterDlssSetup::showOnNewUI()
{
    if (!SSNewUIConfirm::instance().canShow())
    {
        return false;
    }
    if (!gActiveNewUICard.expired())
    {
        return true;
    }

    auto flow = std::make_shared<dlsssetup::FlowState>();
    flow->enterInitial();

    auto card = std::make_shared<SSNewUIConfirm::Card>();
    flow->populateCard(*card);

    card->onToggle = [flow](bool on)
    {
        flow->licenseAccepted = on;
    };

    card->live = [flow](SSNewUIConfirm::Card& c) -> bool
    {
        flow->pollInstaller();
        flow->populateCard(c);
        return true;
    };

    card->onAnswer = [flow, weakCard = std::weak_ptr<SSNewUIConfirm::Card>(card)](const SSNewUIConfirm::Card::Answer& a) -> bool
    {
        if (a.button < 0 || size_t(a.button) >= flow->cardActions.size())
        {
            return true;
        }
        flow->licenseAccepted        = a.toggle;
        const dlsssetup::Action act  = flow->cardActions[size_t(a.button)];
        const bool              done = flow->handleAction(act);
        if (!done)
        {
            if (auto locked = weakCard.lock())
            {
                flow->populateCard(*locked);
            }
        }
        return done;
    };

    card->onDismiss = []()
    {
        gActiveNewUICard.reset();
        const LLDlssInstaller::Snapshot snap = LLDlssInstaller::instance().snapshot();
        if (!snap.active())
        {
            LLDlssInstaller::instance().reset();
        }
    };

    if (!SSNewUIConfirm::instance().show(card))
    {
        return false;
    }
    gActiveNewUICard = card;
    return true;
}

bool LLFloaterDlssSetup::postBuild()
{
    mMessage      = getChild<LLTextEditor>("message_editor");
    mProgress     = getChild<LLProgressBar>("progress");
    mLicenseCheck = getChild<LLCheckBoxCtrl>("license_check");
    mLicenseCheck->setCommitCallback([this](LLUICtrl*, const LLSD&) { onLicenseToggle(); });

    static constexpr const char* kButtonNames[4] = { "btn_1", "btn_2", "btn_3", "btn_4" };
    for (size_t i = 0; i < mButtons.size(); ++i)
    {
        mButtons[i] = getChild<LLButton>(kButtonNames[i]);
        mButtons[i]->setCommitCallback([this, i](LLUICtrl*, const LLSD&) { onSlotButton(i); });
    }
    return true;
}

void LLFloaterDlssSetup::onOpen(const LLSD& key)
{
    if (showOnNewUI())
    {
        closeFloater();
        return;
    }
    LLFloater::onOpen(key);
    mLastTitle.clear();
    mLastMessage.clear();
    mLastStep = -1;
    mFlow->enterInitial();
    syncWidgets();
}

void LLFloaterDlssSetup::draw()
{
    mFlow->pollInstaller();
    syncWidgets();
    LLFloater::draw();
}

void LLFloaterDlssSetup::onClose(bool app_quitting)
{
    const LLDlssInstaller::Snapshot snap = LLDlssInstaller::instance().snapshot();
    if (app_quitting && snap.active())
    {
        LLDlssInstaller::instance().cancel();
    }
    else if (!snap.active())
    {
        LLDlssInstaller::instance().reset();
    }
    LLFloater::onClose(app_quitting);
}

void LLFloaterDlssSetup::onLicenseToggle()
{
    if (mLicenseCheck)
    {
        mFlow->licenseAccepted = mLicenseCheck->get();
        syncWidgets();
    }
}

void LLFloaterDlssSetup::onSlotButton(size_t slot)
{
    if (slot >= mSlotActions.size())
    {
        return;
    }
    const auto action = static_cast<dlsssetup::Action>(mSlotActions[slot]);
    if (mFlow->handleAction(action))
    {
        closeFloater();
        return;
    }
    syncWidgets();
}

void LLFloaterDlssSetup::syncWidgets()
{
    const dlsssetup::ViewModel vm = mFlow->buildView();

    if (vm.title != mLastTitle)
    {
        mLastTitle = vm.title;
        setTitle(vm.title);
    }

    if (mMessage && vm.message != mLastMessage)
    {
        mLastMessage = vm.message;
        mMessage->setText(vm.message);
    }

    if (mProgress)
    {
        mProgress->setVisible(vm.hasProgress);
        if (vm.hasProgress)
        {
            mProgress->setValue(vm.progress * 100.0f);
        }
    }

    const int curStep = static_cast<int>(mFlow->step);
    if (mLicenseCheck)
    {
        mLicenseCheck->setVisible(vm.hasToggle);
        if (vm.hasToggle)
        {
            mLicenseCheck->setLabel(vm.toggleLabel);
            if (curStep != mLastStep)
            {
                mLicenseCheck->set(mFlow->licenseAccepted);
            }
        }
    }
    mLastStep = curStep;

    const size_t count = std::min(vm.buttons.size(), mButtons.size());
    const size_t start = mButtons.size() - count;
    LLButton*    defaultBtn = nullptr;

    for (size_t i = 0; i < mButtons.size(); ++i)
    {
        LLButton* btn = mButtons[i];
        if (!btn)
        {
            continue;
        }
        if (i < start)
        {
            btn->setVisible(false);
            btn->setEnabled(false);
            mSlotActions[i] = static_cast<int>(dlsssetup::Action::None);
            continue;
        }
        const dlsssetup::ButtonSpec& spec = vm.buttons[i - start];
        const bool enabled = !(spec.needsToggle && !mFlow->licenseAccepted)
                             && !(spec.action == dlsssetup::Action::CancelInstall && mFlow->cancelPending);
        btn->setVisible(true);
        btn->setEnabled(enabled);
        btn->setLabel(spec.label);
        mSlotActions[i] = static_cast<int>(spec.action);
        if (spec.primary && enabled)
        {
            defaultBtn = btn;
        }
    }

    setDefaultBtn(defaultBtn);
}
