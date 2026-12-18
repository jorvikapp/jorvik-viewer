// A vendor: pay the price, get the item; a wrong amount is refunded.
integer gPrice = 10;

default
{
    state_entry()
    {
        llRequestPermissions(llGetOwner(), PERMISSION_DEBIT);
    }

    run_time_permissions(integer perms)
    {
        if (perms & PERMISSION_DEBIT)
            state open;
    }
}

state open
{
    state_entry()
    {
        llSetPayPrice(PAY_HIDE, [gPrice, PAY_HIDE, PAY_HIDE, PAY_HIDE]);
    }

    money(key payer, integer amount)
    {
        if (amount != gPrice)
        {
            llTransferLindenDollars(payer, amount);
            return;
        }
        llGiveInventory(payer, llGetInventoryName(INVENTORY_OBJECT, 0));
    }

    transaction_result(key id, integer success, string data)
    {
        if (!success)
            llOwnerSay("Refund failed: " + data);
    }
}
