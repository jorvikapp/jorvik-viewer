// Operators, their order, and casts.
default
{
    state_entry()
    {
        integer a = 6;
        integer b = 3;
        float   f = 2.5;
        string  s;
        integer r;
        r = a + b * 2 - a / b % 4;
        r = (a & b) | (a ^ b) | ~a;
        r = a << 2 >> 1;
        r = a == b || a != b && !b;
        r = a < b == b > a;
        r = a <= b != a >= b;
        r = -a + -(-b);
        r += 2; r -= 1; r *= 3; r /= 2; r %= 5;
        f *= 2;
        f = a * f / 3;
        s = (string)a + (string)f + (string)(a + b);
        s = (string)((float)a);
        r = (integer)"42" + (integer)3.7 + (integer)("0x" + "1F");
        f = (float)"1.5" + (float)a;
        key k = (key)s;
        s = (string)k;
        list l = (list)a + [b, f, s, k];
        s = (string)l;
        r = a = b = 7;
        r = (a = 2) + (b = 3);
        r = a++ + ++b - b-- - --a;
        llOwnerSay(s + " " + (string)r + " " + (string)llGetListLength(l));
    }
}
