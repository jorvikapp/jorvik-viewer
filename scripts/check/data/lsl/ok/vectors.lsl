// Vector and rotation literals next to comparisons, shifts and members.
vector   gPos = <1.0, 2.0, 3.0>;
rotation gRot = <0.0, 0.0, 0.0, 1.0>;
quaternion gQuat = ZERO_ROTATION;

default
{
    state_entry()
    {
        vector v = <1, 2, 3> * 2.0;
        vector w = <v.x, v.y * 2, -v.z>;
        integer near = llVecDist(v, w) < 3.0;
        integer far = 3.0 < llVecDist(v, w);
        integer same = v == <2.0, 4.0, 6.0>;
        integer shifted = <1, 2, 3> == v || 1 << 2 > 3;
        rotation r = <0, 0, 0, 1> * gRot;
        r = llEuler2Rot(<0, 0, PI_BY_TWO>) * r;
        v = v * r;
        v = v / r;
        v = v % w;
        float dot = v * w;
        v.x = 5;
        v.y += 1.0;
        r.s = 1.0;
        gPos.z = llList2Float([1.5], 0);
        w = <llFrand(1.0), llFrand(2.0), (float)near>;
        if (<0.0, 0.0, 1.0> != llRot2Up(r))
            llOwnerSay((string)v + (string)r + (string)dot + (string)far + (string)same + (string)shifted + (string)gQuat);
    }
}
