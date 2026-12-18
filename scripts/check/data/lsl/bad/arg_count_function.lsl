// expect: 11:9 ArgCount
greet(string who, integer times)
{
    llOwnerSay(who + (string)times);
}

default
{
    state_entry()
    {
        greet("you");
    }
}
