// Settings read from a notecard, line by line.
string  gCard = "config";
integer gLine;
key     gQuery;
list    gSettings;

default
{
    state_entry()
    {
        if (llGetInventoryType(gCard) == INVENTORY_NOTECARD)
            gQuery = llGetNotecardLine(gCard, gLine = 0);
    }

    dataserver(key query, string data)
    {
        if (query != gQuery)
            return;
        if (data == EOF)
        {
            llOwnerSay("Read " + (string)gLine + " lines");
            return;
        }
        data = llStringTrim(data, STRING_TRIM);
        if (data != "" && llGetSubString(data, 0, 0) != "#")
        {
            list kv = llParseString2List(data, ["="], []);
            gSettings += [llStringTrim(llList2String(kv, 0), STRING_TRIM), llStringTrim(llList2String(kv, 1), STRING_TRIM)];
        }
        gQuery = llGetNotecardLine(gCard, ++gLine);
    }

    changed(integer change)
    {
        if (change & CHANGED_INVENTORY)
            llResetScript();
    }
}
