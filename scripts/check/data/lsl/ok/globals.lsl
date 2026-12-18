// Globals of every type, one from another, from constants.
integer  gInt = 7;
float    gFloat = 1.5;
string   gStr = "a";
key      gKey = "00000000-0000-0000-0000-000000000000";
vector   gVec = <1, 2, 3>;
rotation gRot = <0, 0, 0, 1>;
list     gList = [1, 2.0, "three", <4, 4, 4>];
integer  gCopy = gInt;
string   gNoValue;
list     gEmpty = [];
float    gNeg = -1.5;
vector   gZero = ZERO_VECTOR;
integer  gConst = PUBLIC_CHANNEL;

default
{
    state_entry()
    {
        llOwnerSay((string)gInt + (string)gFloat + gStr + (string)gKey + (string)gVec + (string)gRot + (string)gList
            + (string)gCopy + gNoValue + (string)gEmpty + (string)gNeg + (string)gZero + (string)gConst);
    }
}
