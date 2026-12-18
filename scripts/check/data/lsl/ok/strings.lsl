// String escapes, and comment markers inside strings.
string gText = "Line one\nLine two\ttabbed \"quoted\" back\\slash";
string gUrl = "http://example.com/a//b /* not a comment */";

default
{
    state_entry()
    {
        string s = "// not a comment either";
        s += "\"";
        s += "";
        llOwnerSay(gText + gUrl + s + "\\");
    }
}
