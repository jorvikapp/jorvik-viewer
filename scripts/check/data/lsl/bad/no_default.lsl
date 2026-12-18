// expect: 1:1 NoDefault
integer gX;

state other
{
    state_entry()
    {
        gX = 1;
    }
}
