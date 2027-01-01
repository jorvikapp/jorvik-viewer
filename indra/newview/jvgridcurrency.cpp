/**
 * @file jvgridcurrency.cpp
 * @brief Learns what the grid calls its money, and where it is bought
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Jorvik Viewer Source Code
 * Copyright (C) 2026, Xuruh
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
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"

#include "jvgridcurrency.h"

#include "jvcurrency.h"
#include "llagent.h"
#include "llgridinfo.h"
#include "llmenugl.h"
#include "llrootview.h"
#include "llspinctrl.h"
#include "llstatusbar.h"
#include "lltextbox.h"
#include "llviewermenu.h"
#include "lltimer.h"
#include "llviewernetwork.h"
#include "llviewerregion.h"
#include "llviewerwindow.h"

#include <map>
#include <set>

namespace
{
    std::string sLoginName;
    std::string sBalanceGrid; // the grid the balance was last asked from
    std::string sHomeGrid; // the address of the grid we logged in to, as its regions send it

    // What a grid's info page calls the money, by the grid's address
    struct Asked
    {
        std::string name;
        bool asking = false;
        F64 again_at = 0.0; // after a failed try
    };
    std::map<std::string, Asked> sAsked;
    const F64 ASK_AGAIN_SECS = 300.0;

    // A grid that does not name its money: OS$, as Firestorm shows. L$ is Second Life's,
    // and is shown elsewhere only where the grid itself says so.
    std::string unnamed()
    {
        return LLGridManager::getInstance()->isSystemGrid() ? JVCurrency::linden() : std::string("OS$");
    }

    LLSD regionExtras()
    {
        LLViewerRegion* region = gAgent.getRegion();
        if (!region || !region->simulatorFeaturesReceived() || LLGridManager::getInstance()->isSystemGrid())
        {
            return LLSD();
        }
        LLSD features;
        region->getSimulatorFeatures(features);
        return features["OpenSimExtras"];
    }

    // Menus, and the price boxes of windows that are kept, are made once: the few that
    // name the money are changed in place. Nothing people wrote is looked at.
    void renameMade(LLView* view, const std::string& from, const std::string& to, std::set<LLView*>& done)
    {
        if (!view || !done.insert(view).second)
        {
            return;
        }
        if (LLMenuItemGL* item = dynamic_cast<LLMenuItemGL*>(view))
        {
            const std::string label = item->getLabelTemplate();
            const std::string renamed = JVCurrency::renamed(label, from, to);
            if (renamed != label)
            {
                item->setLabel(renamed);
                if (item->getMenu())
                {
                    item->getMenu()->needsArrange();
                }
            }
            if (LLMenuItemBranchGL* branch = dynamic_cast<LLMenuItemBranchGL*>(item))
            {
                renameMade(branch->getBranch(), from, to, done);
            }
        }
        else if (LLSpinCtrl* price = dynamic_cast<LLSpinCtrl*>(view))
        {
            if (price->getName() == "Edit Cost" || price->getName() == "spin_enrollment_fee")
            {
                for (LLView* child : *price->getChildList())
                {
                    if (LLTextBox* label = dynamic_cast<LLTextBox*>(child))
                    {
                        price->setLabel(JVCurrency::renamed(label->getText(), from, to));
                        break;
                    }
                }
            }
            return;
        }
        for (LLView* child : *view->getChildList())
        {
            renameMade(child, from, to, done);
        }
    }

    void use(const std::string& name)
    {
        const std::string before = JVCurrency::symbol();
        if (!JVCurrency::set(name))
        {
            return;
        }
        LL_INFOS("Currency") << "The money here is called " << JVCurrency::symbol() << LL_ENDL;
        const std::string now = JVCurrency::symbol();
        std::set<LLView*> done;
        renameMade(gMenuBarView, before, now, done);
        renameMade(gMenuHolder, before, now, done);
        if (gViewerWindow)
        {
            renameMade(gViewerWindow->getRootView(), before, now, done);
        }
        if (gStatusBar)
        {
            gStatusBar->renameCurrency(before, now);
        }
    }
}

namespace
{
    // The money's name on the info page of the grid at this address, or empty: not named, or
    // not known yet. Then the page is asked, and update() runs again when it answers.
    std::string fromGridPage(const std::string& grid)
    {
        const bool web = LLStringUtil::startsWith(grid, "http://") || LLStringUtil::startsWith(grid, "https://");
        if (grid.empty() || (!web && grid.find("://") != std::string::npos))
        {
            return std::string();
        }
        const auto [known, first] = sAsked.try_emplace(grid);
        Asked& asked = known->second;
        const F64 now = LLTimer::getTotalSeconds().value();
        const bool retry = asked.again_at > 0.0 && now >= asked.again_at;
        if (!asked.asking && (first || retry))
        {
            asked.asking = true;
            asked.again_at = 0.0;
            LLGridInfo::askFromURI(grid, [grid](bool answered, const LLSD& info)
            {
                Asked& page = sAsked[grid];
                page.asking = false;
                page.again_at = answered ? 0.0 : LLTimer::getTotalSeconds().value() + ASK_AGAIN_SECS;
                page.name = JVCurrency::cleaned(info["CurrencySymbol"].asString());
                LL_INFOS("Currency") << "The info page of " << grid << (answered ? " names its money \"" : " did not answer \"")
                                     << page.name << "\"" << LL_ENDL;
                if (!page.name.empty())
                {
                    JVGridCurrency::update();
                }
            });
        }
        return asked.name;
    }
}

void JVGridCurrency::setFromLogin(const std::string& name)
{
    sLoginName = LLGridManager::getInstance()->isSystemGrid() ? std::string() : JVCurrency::cleaned(name);
    sHomeGrid.clear();
    sBalanceGrid.clear();
    use(sLoginName.empty() ? unnamed() : sLoginName);
}

void JVGridCurrency::update()
{
    LLViewerRegion* region = gAgent.getRegion();
    if (!region || !region->simulatorFeaturesReceived())
    {
        return; // not known yet: asked again when they arrive
    }
    const LLSD extras = regionExtras();
    const std::string sent = extras["currency"].asString();
    const std::string name = JVCurrency::cleaned(sent);
    LL_INFOS("Currency") << "Region " << region->getName() << " names its money \"" << sent << "\""
                         << (sent.empty() || !name.empty() ? "" : " (not usable)")
                         << ", its grid is " << extras["GridURL"].asString() << LL_ENDL;

    std::string grid = extras["GridURL"].asString();
    LLStringUtil::trim(grid);
    LLStringUtil::toLower(grid);
    while (!grid.empty() && grid.back() == '/')
    {
        grid.pop_back();
    }
    if (sBalanceGrid != grid)
    {
        // Every grid has its own money: ask for the balance here, or the last grid's stays shown
        // until this one sends it (OSgrid took over a minute). Login asks for the first.
        if (!sBalanceGrid.empty())
        {
            LLStatusBar::sendMoneyBalanceRequest();
        }
        sBalanceGrid = grid;
    }
    if (sHomeGrid.empty())
    {
        sHomeGrid = grid; // the first region after login
    }
    if (!name.empty())
    {
        use(name);
        return;
    }
    const std::string page = fromGridPage(grid);
    // The login answer is about the grid we logged in to, not one we visit.
    const bool home = grid.empty() || grid == sHomeGrid;
    use(!page.empty() ? page : home && !sLoginName.empty() ? sLoginName : unnamed());
}

std::string JVGridCurrency::helperURI()
{
    std::string uri = regionExtras()["currency-base-uri"].asString();
    if (LLStringUtil::startsWith(uri, "http://") || LLStringUtil::startsWith(uri, "https://"))
    {
        if (uri.back() != '/')
        {
            uri += '/';
        }
        return uri;
    }
    return LLGridManager::getInstance()->getHelperURI();
}
