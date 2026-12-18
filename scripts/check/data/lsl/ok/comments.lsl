/* A block comment
   over lines, /* with an opener inside, closed once: */
// a line comment with "quotes" and /* markers
integer /* inside a declaration */ gX = 1; // after
default /* between */ {
    state_entry() // after a header
    {
        gX = /* mid-expression */ gX + 1;
        // llOwnerSay("commented out");
        /* llOwnerSay("also"); */
        llOwnerSay((string)gX); /* trailing */
    }
}
