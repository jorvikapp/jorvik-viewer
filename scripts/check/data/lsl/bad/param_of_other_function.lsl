// expect: 9:24 UnknownName
twice(integer n)
{
    llOwnerSay((string)(n * 2));
}

thrice()
{
    llOwnerSay((string)n);
}

default
{
    state_entry()
    {
        twice(2);
    }
}
