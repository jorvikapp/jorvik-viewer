// confirmed in world (2026-12-06), compiles: print(), the compiler's own word (not in the keyword file)
default
{
    state_entry()
    {
        print("hello");
        print(1);
    }
}
