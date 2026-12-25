#ifdef NB_POINTS

const FVector2D NbStance(-100.f, -124.f);
const float NbStanceFacing = 75.f;

const FVector2D NbStanceLeft(-92.f, -127.f), NbStanceRight(-112.f, -130.f);
const float NbStanceToeLeft = 70.f, NbStanceToeRight = 82.f;

const FVector NbGripHandle(126.69f, 1.42f, 24.44f);
const FVector NbGripCorner(131.f, 1.5f, 36.f);
const FVector NbGripFrame(134.f, -25.3f, 64.1f);
const FVector NbGripPull(72.f, -17.f, 10.1f);

constexpr float NbArrive = 0.40f;

constexpr float NbDoorStart2 = 0.47f;
constexpr float NbDoorStart3 = 0.34f;
constexpr float NbPace3 = 0.95f;
constexpr float NbW(float T) { return T <= NbArrive ? T : NbDoorStart3 + (T > NbDoorStart2 ? T - NbDoorStart2 : 0.f) * NbPace3; }
constexpr float NbEnd2 = 2.42f;
constexpr float NbSeconds = NbW(NbEnd2);
const float NbTailSeconds = 0.22f;
#endif

#ifdef NB_KEYS

NB_PEL(NbArrive, NbStance.X, NbStance.Y, Z0 - 4.5f, NbStanceFacing - 2.f);
NB_PEL(0.72f, -103.f, -127.f, Z0 - 3.5f, 62.f);
NB_PEL(0.98f, -95.f, -125.5f, Z0 - 1.5f, 48.f);
NB_PEL(1.22f, -63.f, -119.5f, Z0 - 1.5f, 38.f);
NB_PEL(1.38f, -43.f, -110.f, Z0 - 3.f, 30.f);
NB_PEL(1.54f, -37.5f, -103.f, FMath::Min(Z0 - 9.f, 87.f), 27.f);
NB_PEL(1.70f, -31.f, -94.f, 72.f, 22.f);
NB_PEL(1.86f, -24.5f, -82.f, 58.f, 15.f);
NB_PEL(1.98f, -19.5f, -70.f, 51.f, 9.f);
NB_PEL(2.06f, -16.f, -58.f, 48.8f, 5.f);
NB_PEL(2.12f, -15.2f, -54.5f, 48.3f, 3.f);
NB_SEAT(2.40f);
NB_SEAT(NbEnd2);

NB_DOOR(NbDoorStart2, 0.f); NB_DOOR(0.53f, 5.5f); NB_DOOR(0.72f, 24.f); NB_DOOR(0.84f, 30.f); NB_DOOR(1.00f, 39.5f); NB_DOOR(1.14f, 45.f);

NB_DOOR(2.06f, 45.f); NB_DOOR(2.17f, 38.5f); NB_DOOR(2.28f, 24.5f); NB_DOOR(2.36f, 10.5f); NB_DOOR(NbEnd2, 0.f); NB_DOOR(NbEnd2 + .08f, -15.5f);

if (!bApproach)
{
    NB_STEP(0, 0.02f, 0.22f, Street(NbStanceLeft.X, NbStanceLeft.Y), 6.f);
    NB_TOE(0, 0.02f, Yaw0[0]); NB_TOE(0, 0.22f, NbStanceToeLeft);
}
NB_STEP(0, 1.02f, 1.28f, Street(-42., -114.), 7.f);
NB_PATH3(0, 1.88f, 2.16f, Way(-20. + Wide, -100., OverSill, 0.), Way(12. + Wide, -78., OverSill, 0.), Way(34., -60., OnFloor, 0.), SeatAnkle[0]);
NB_TOE(0, 1.02f, NbStanceToeLeft); NB_TOE(0, 1.28f, 35.f);
S.Foot[0].In0 = Shift + NbW(1.88f); S.Foot[0].In1 = Shift + NbW(2.12f);

if (!bApproach)
{
    NB_STEP(1, 0.22f, 0.50f, Street(NbStanceRight.X, NbStanceRight.Y), 6.f);
    NB_TOE(1, 0.22f, Yaw0[1]); NB_TOE(1, 0.50f, NbStanceToeRight);
}
NB_STEP(1, 0.74f, 1.00f, Street(-72., -114.), 7.f);
NB_PATH3(1, 1.28f, 1.86f, Way(-38., -99., OverSill, 1.), Way(0., -74., OverSill, .6), Way(24., -52., OnFloor, .3), Way(36., -42., SeatAnkle[1].Z, 0.));
NB_STEP(1, 2.10f, 2.36f, SeatAnkle[1], 2.5f);
NB_TOE(1, 0.74f, NbStanceToeRight); NB_TOE(1, 1.00f, 45.f);
S.Foot[1].In0 = Shift + NbW(1.28f); S.Foot[1].In1 = Shift + NbW(1.80f);

S.ReachFrom = FMath::Max(.02f, Shift - 0.08f);
NB_HOLD(0.30f, 0.72f, Body->Handle, FVector(-.5f, -1.f, -.18f));
NB_HOLD(0.84f, 0.86f, Body->Corner, FVector(-.3f, -1.f, -.5f));
NB_HOLD(1.04f, 1.74f, Body->Frame, FVector(-.35f, -.8f, -.7f));
NB_HOLD(2.04f, NbEnd2, Body->Pull, FVector(-.3f, -.6f, -1.f));

S.WheelFrom = Shift + NbW(1.30f);
S.WheelTo = Shift + NbW(1.94f);
S.SwingOff = Shift + NbW(1.44f);

NB_KEY(S.GripLean, 0.00f, 0.f); NB_KEY(S.GripLean, 0.28f, 1.f); NB_KEY(S.GripLean, 0.72f, 1.f); NB_KEY(S.GripLean, 0.94f, .6f);
NB_KEY(S.GripLean, 1.62f, .6f); NB_KEY(S.GripLean, 1.76f, 0.f); NB_KEY(S.GripLean, 1.86f, 0.f); NB_KEY(S.GripLean, 2.04f, 1.f); NB_KEY(S.GripLean, 2.22f, 1.f); NB_KEY(S.GripLean, 2.40f, 0.f);

NB_KEY(S.Twist, 0.02f, 0.f); NB_KEY(S.Twist, 0.30f, 22.f); NB_KEY(S.Twist, 0.72f, 14.f); NB_KEY(S.Twist, 0.98f, 2.f);
NB_KEY(S.Twist, 1.24f, -10.f); NB_KEY(S.Twist, 1.58f, -16.f); NB_KEY(S.Twist, 1.96f, -10.f); NB_KEY(S.Twist, 2.24f, 0.f);

NB_DUCK(NbDoorStart2, 0.f); NB_DUCK(0.68f, -5.f); NB_DUCK(0.96f, 0.f);
NB_DUCK(1.24f, 0.f); NB_DUCK(1.48f, -12.f); NB_DUCK(1.73f, -26.f); NB_DUCK(1.91f, -34.f); NB_DUCK(2.00f, -33.f); NB_DUCK(2.06f, -30.f); NB_DUCK(2.24f, -18.f); NB_DUCK(2.40f, 0.f);
NB_KEY(S.TiltX, 1.24f, 0.f); NB_KEY(S.TiltX, 1.48f, 8.f); NB_KEY(S.TiltX, 1.76f, 0.f);
if (Body->Fore > 0.f) { NB_KEY(S.TiltX, 1.94f, Body->Fore); NB_KEY(S.TiltX, 2.26f, Body->Fore); NB_KEY(S.TiltX, 2.41f, 0.f); }

NB_KEY(S.WTrunk, 1.24f, 0.f); NB_KEY(S.WTrunk, 1.84f, 1.f);
NB_KEY(S.WArmL, 2.18f, 0.f); NB_KEY(S.WArmL, 2.40f, 1.f);
NB_KEY(S.WArmR, 1.84f, 0.f); NB_KEY(S.WArmR, 2.24f, 1.f);
NB_KEY(S.IkArmR, 1.12f, 0.f); NB_KEY(S.IkArmR, 1.46f, 1.f); NB_KEY(S.IkArmR, NbEnd2 - 0.24f, 1.f); NB_KEY(S.IkArmR, NbEnd2 - 0.02f, 0.f);

NB_KEY(S.Nod, 0.00f, 0.f); NB_KEY(S.Nod, 0.26f, 26.f); NB_KEY(S.Nod, 0.70f, 20.f); NB_KEY(S.Nod, 1.00f, 8.f);
NB_KEY(S.Nod, 1.24f, 14.f); NB_KEY(S.Nod, 1.54f, 24.f); NB_KEY(S.Nod, 1.91f, 34.f); NB_KEY(S.Nod, 2.08f, 26.f); if (Body->Fore > 0.f) { NB_KEY(S.Nod, 2.20f, 54.f); NB_KEY(S.Nod, 2.32f, 54.f); } else NB_KEY(S.Nod, 2.20f, 12.f);
NB_KEY(S.Nod, 2.38f, 0.f);

NB_KEY(S.CurlL, 0.14f, 0.f); NB_KEY(S.CurlL, 0.30f, 1.f); NB_KEY(S.CurlL, 1.74f, 1.f); NB_KEY(S.CurlL, 1.87f, .35f); NB_KEY(S.CurlL, 1.97f, .5f); NB_KEY(S.CurlL, 2.04f, 1.f); NB_KEY(S.CurlL, 2.26f, 1.f); NB_KEY(S.CurlL, 2.40f, .3f);
NB_KEY(S.CurlR, 1.74f, 0.f); NB_KEY(S.CurlR, 1.94f, .6f); NB_KEY(S.CurlR, 2.08f, .6f); NB_KEY(S.CurlR, 2.30f, 0.f);

NB_KEY(S.Free, 0.36f, 0.f); NB_KEY(S.Free, 0.64f, -16.f); NB_KEY(S.Free, 0.88f, -6.f); NB_KEY(S.Free, 1.12f, 0.f);
#endif
