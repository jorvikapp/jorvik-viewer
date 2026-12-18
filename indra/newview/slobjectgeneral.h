// #703 The General model (decision 29, one model for classic Edit's General panel and the new interface's Edit window):
// reading names, owners, permissions, sale and click action from the selection, and sending them the way classic's
// LLPanelPermissions does. Both act on the whole selection.
#pragma once

#include "lluuid.h"
#include "slbuildrules.h"
#include "stdtypes.h"

#include <string>

class SLObjectGeneral
{
public:
    enum class PermField { GroupShare, AnyoneMove, AnyoneCopy, NextCopy, NextModify, NextTransfer };

    struct State
    {
        bool        any   = false;
        int         count = 0;          // objects (roots when a root is selected), as classic counts them
        bool        rootSelected = false;
        bool        attachment   = false;
        std::string name, description;  // empty with several objects (classic shows them empty)
        LLUUID      creator, owner, lastOwner, group;
        std::string creatorName, ownerName, groupName;
        bool        creatorsSame = false, ownersSame = false, groupsSame = false;
        bool        groupOwned = false, publicOwned = false, isOwner = false;

        slbuild::PermInput perms;
        slbuild::PermGrid  grid;

        bool              forSale = false, forSaleMixed = false, priceMixed = false;
        int               numForSale = 0;
        slbuild::SaleKind saleKind   = slbuild::SaleKind::Copy;
        int               price      = 0; // what For sale and Sell send (classic's)
        std::string       priceText;
        slbuild::SaleRules sale;
        bool              canSetForSale = false, canSetPrice = false, canSetKind = false;

        std::string clickAction = "Touch";
        bool        clickMixed = false, canSetClick = false;
        bool        inSearch = false, searchMixed = false, canSetSearch = false;

        bool canEditName = false, canDeed = false, canSetGroup = false;
        std::string lockedWhy; // why Name and Description cannot change (rule 6.2)
    };

    static State read();

    static void setName(const std::string& value);
    static void setDescription(const std::string& value);
    static void setPerm(PermField field, bool on);
    static void setGroup(const LLUUID& group);
    // Opens classic's group picker; the chosen group is sent through setGroup.
    static void chooseGroup();
    // Asks first (classic's DeedObjectToGroup); sends only on OK.
    static void deed();
    // price < 0 turns the sale off, as classic does with an invalid price.
    static void setSale(bool forSale, slbuild::SaleKind kind, S32 price);
    // false when classic refuses it (Buy on something not for sale); the caller shows the old value again.
    static bool setClickAction(const std::string& value);
    static void setIncludeInSearch(bool on);

    static std::string clickValue(U8 action);
};
