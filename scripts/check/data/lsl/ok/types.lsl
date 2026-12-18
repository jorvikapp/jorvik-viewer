// The types the language accepts (step 2 of the check): every fit and every arithmetic row, never marked.
integer gI = 1;
float gF = 1;            // an integer where a float is wanted
string gS = "a";
key gK = "a";            // a string where a key is wanted
vector gV = <1.0, 2.0, 3.0>;
rotation gR = <0.0, 0.0, 0.0, 1.0>;
list gL = [1, "a"];

float half(float x)
{
    return x / 2;        // a float from a float and an integer
}

string named(key k)
{
    return k;            // a key where a string is wanted
}

key owner()
{
    return "00000000-0000-0000-0000-000000000000"; // a string where a key is wanted
}

default
{
    state_entry()
    {
        integer i = gI + 2 - 3 * 4 / 5 % 6;
        float f = gI + 1.5;
        f = 1.5 - gI;
        f = gF * gI;
        f = gI / 2.0;
        f = 3;
        string s = gS + "b";
        s = gK;
        key k = s;
        list l = gL + 1;
        l = 1.5 + l;
        l = l + gL;
        l = "x" + l;
        vector v = gV + gV;
        v = gV - gV;
        f = gV * gV;
        v = gV * 2;
        v = gV * 2.0;
        v = gV / 2;
        v = 2 * gV;
        v = 2.0 * gV;
        v = gV * gR;
        v = gV / gR;
        v = gV % gV;
        rotation r = gR + gR;
        r = gR - gR;
        r = gR * gR;
        r = gR / gR;
        f = gV.x;
        i = gI == 1;
        i = gS != "a";
        i = gI < 2 && gF > 1.0 || !gI;
        i = gI & 1 | 2 ^ 3;
        i = gI << 1 >> 1;
        i = ~gI;
        f = -gF;
        i = (integer)gS;
        s = (string)gV;
        llSay(0, k);
        llSetPos(v);
        llSetRot(r);
        llSetTimerEvent(5);
        llSetText(named(owner()), <1, 1, 1>, half(2));
        if (l) ;
        if (s) ;
        while (k) jump out;
        @out;
        s += 1;
        f += 1;
        (llSay(0, "x"));
        for (llSay(0, "a"); i < 3; llSay(0, "b")) i++;
        print(f);
    }
}
