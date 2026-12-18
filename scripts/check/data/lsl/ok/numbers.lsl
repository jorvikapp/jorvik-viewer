// Number forms.
default
{
    state_entry()
    {
        float a = 1.;
        float b = .5;
        float c = 1e5;
        float d = 1.5e-3;
        float e = 2.5E+2;
        float g = 10;
        integer h = 0x1F;
        integer i = 0xfF;
        integer j = -2147483648;
        integer k = 007;
        llOwnerSay((string)(a + b + c + d + e + g) + (string)(h + i + j + k));
    }
}
