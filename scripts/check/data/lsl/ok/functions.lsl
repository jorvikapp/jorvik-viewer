// Functions used before their definitions, recursion, every return type.
integer fact(integer n)
{
    if (n <= 1)
        return 1;
    return n * fact(n - 1);
}

string describe(integer n)
{
    return "fact " + (string)n + " = " + (string)fact(n) + ", half " + (string)half(n);
}

float half(float x) { return x / 2; }
key id(key k) { return k; }
vector up(vector v) { return v + <0, 0, 1>; }
rotation turn(rotation r) { return r * llEuler2Rot(<0, 0, PI>); }
list wrap(integer x) { return [x]; }
nothing() { }
done(integer quiet) { if (quiet) return; llOwnerSay("done"); }

default
{
    state_entry()
    {
        llOwnerSay(describe(5) + (string)id(NULL_KEY) + (string)up(ZERO_VECTOR) + (string)turn(ZERO_ROTATION) + (string)wrap(1));
        nothing();
        done(TRUE);
    }
}
