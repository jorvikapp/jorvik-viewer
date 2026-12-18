// Lists: sorted, strided, cut and joined.
list gPeople = ["Ann", 3, "Bob", 7, "Cy", 5];

default
{
    state_entry()
    {
        list sorted = llListSort(gPeople, 2, FALSE);
        integer i;
        integer n = llGetListLength(sorted);
        for (i = 0; i < n; i += 2)
            llOwnerSay(llList2String(sorted, i) + ": " + (string)llList2Integer(sorted, i + 1));
        list names = llList2ListStrided(gPeople, 0, -1, 2);
        list empty = [];
        if (names != [] && !llGetListLength(empty))
            llOwnerSay(llList2CSV(names));
        gPeople = llDeleteSubList(gPeople, 0, 1) + ["Dee", 9];
        gPeople = llListReplaceList(gPeople, ["Eve"], 0, 0);
        string csv = llDumpList2String(llList2List(gPeople, -2, -1), ",");
        llOwnerSay(csv + (string)llListFindList(gPeople, ["Dee"]));
    }
}
