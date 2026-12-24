// BNR34 multilink hardpoints, cm from the hub at design ride height:
// X forward, inboard distance, Z up. Tools/Art/skyline_suspension.py reads this table.
// LINK(name, axle, innerX, innerIn, innerZ, outerX, outerIn, outerZ)
LINK(FrontLower,   0,   0,38,-13,    0, 9,-12.5)
LINK(FrontTension, 0,  27,36,-11,  1.5, 9,-12.5)
LINK(FrontUpperA,  0,   9,35, 23,   -1,15, 29)
LINK(FrontUpperB,  0, -12,35, 23,   -1,15, 29)
LINK(FrontTie,     0, -15,37, -2,  -13,10, -2)
LINK(RearLowerA,   1,   7,37,-13,    5, 9,-13)
LINK(RearLowerB,   1, -13,37,-12,   -6, 9,-13)
LINK(RearUpperA,   1,  10,34, 13,    3,12, 17)
LINK(RearUpperB,   1, -11,34, 13,   -3,12, 17)
LINK(RearTraction, 1,  30,31, -6,    6,10, -9)
LINK(RearToe,      1, -24,36, -7,  -15,10, -7)
