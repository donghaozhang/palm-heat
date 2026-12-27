#include "PalmPose.h"
#include "Animation/AnimNodeBase.h"
#include "BoneContainer.h"
#include "BonePose.h"
#include "HAL/IConsoleManager.h"

// The space of the mesh: X to his left, Y to the front, Z up, the origin on the floor between his feet.

namespace
{
TAutoConsoleVariable<int32> CVarGrip(TEXT("palm.Life.Grip"), 1, TEXT("1 = the hand closes round a cup, an ice cream or the handle of an umbrella, and the cups and the guitar are modelled. 0 = the plain shapes before an open hand, as before."));
TAutoConsoleVariable<int32> CVarSitTalk(TEXT("palm.Life.SitTalk"), 1, TEXT("1 = who sits and talks moves the free hand above the table or his lap. 0 = his arms are those of the clip of somebody who stands, as before."), ECVF_RenderThreadSafe);
TAutoConsoleVariable<int32> CVarHoldOn(TEXT("palm.Life.HoldOn"), 1, TEXT("1 = who talks or waves with an umbrella, a cup or a tray in his right hand keeps that hand up and uses the other one. 0 = both arms are the clip's, and an umbrella sinks to his face, as before."));
TAutoConsoleVariable<int32> CVarHands(TEXT("palm.Life.Hands"), 1, TEXT("1 = crossed arms lie before the chest with a hand on each of them, hands in the pockets are in there, who claps does it with his palms, who calls has the phone at his ear and who ducks lays his hands on his head. 0 = one arm comes out of the chest, the hands hang before the trousers, the wrists cross, the phone is inside the neck and the fingers come out of the skull, as before."));

enum EPart : int32 { Pelvis, Spine1, Spine3, Spine5, Neck, Head, ArmL, ForeL, HandL, ArmR, ForeR, HandR, LegL, ShinL, FootL, LegR, ShinR, FootR, PartCount };

const TCHAR* const PartNames[PartCount] = {TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_03"), TEXT("spine_05"), TEXT("neck_01"), TEXT("head"), TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"),
    TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r")};

// A wrist, from the chest: to the front, outwards on its own side, up. Turn: degrees the palm looks down from where it looks inwards.
struct FWrist { float Front, Out, Up, Turn; };
struct FHow { const TCHAR* Name; float Lean, Nod; FWrist Left, Right; };      // Lean: back. Nod: the head up.

FHow How[int32(EPalmPose::Count)] = {
    {TEXT("none"),      0.f,   0.f, {},                          {}},
    {TEXT("sit"),       8.f,   0.f, {},                          {}},
    {TEXT("table"),    -6.f,   0.f, {34.f, 14.f, -16.f, 55.f},   {33.f, 13.f, -14.f, 0.f}},
    {TEXT("sitread"),   6.f, -16.f, {33.f, 19.f, -8.f, 8.f},     {33.f, 19.f, -8.f, 8.f}},
    {TEXT("coffee"),    0.f,   0.f, {},                          {26.f, 12.f, -14.f, 0.f}},
    {TEXT("read"),      0.f, -16.f, {33.f, 19.f, -5.f, 8.f},     {33.f, 19.f, -5.f, 8.f}},
    {TEXT("photo"),     0.f,   0.f, {24.f, 7.f, -12.f, 0.f},     {24.f, 7.f, -12.f, 0.f}},
    {TEXT("crossed"),   3.f,   0.f, {15.f, -13.f, -16.f, 35.f},  {20.f, -5.f, -20.f, 35.f}},
    {TEXT("hips"),      2.f,   0.f, {-2.f, 21.f, 8.f, 30.f},     {-2.f, 21.f, 8.f, 30.f}},     // from the hip
    {TEXT("clap"),      0.f,   0.f, {30.f, 4.f, 0.f, 0.f},       {30.f, 4.f, 0.f, 0.f}},
    {TEXT("guitar"),    0.f,  -7.f, {14.f, 42.f, -8.5f, -35.f},  {24.5f, 9.f, -24.f, 20.f}},
    {TEXT("sway"),      0.f,   0.f, {20.f, 20.f, -14.f, 0.f},    {20.f, 20.f, -14.f, 0.f}},
    {TEXT("tray"),      0.f,   0.f, {},                          {10.f, 35.f, 5.f, -60.f}},
    {TEXT("umbrella"),  0.f,   0.f, {},                          {22.f, 9.f, -6.f, 0.f}},
    {TEXT("cower"),   -34.f, -14.f, {8.f, 12.f, 6.f, 0.f},       {8.f, 12.f, 6.f, 0.f}},       // from the head
    {TEXT("push"),     -4.f,   0.f, {},                          {47.f, 9.f, -9.f, -40.f}},      // a door
    {TEXT("pockets"),   2.f,  -3.f, {6.f, 18.f, 1.f, 0.f},      {6.f, 18.f, 1.f, 0.f}},      // from the hip
    {TEXT("onehip"),    1.5f,  0.f, {},                          {-2.f, 21.f, 8.f, 30.f}},    // from the hip
    {TEXT("chat"),      0.f,   0.f, {30.f, 16.f, -9.f, -28.f},   {30.f, 16.f, -9.f, -28.f}},  // while he walks
    {TEXT("point"),     1.f,   2.f, {},                          {55.f, 9.f, 9.f, 40.f}},
    {TEXT("flinch"),  -13.f, -15.f, {17.f, 11.f, -3.f, 0.f},     {17.f, 9.f, 1.f, 0.f}},      // from the head, as the next four
    {TEXT("shield"),  -12.f,  -9.f, {1.f, 12.f, 9.f, 0.f},       {-1.f, 11.f, 10.f, 0.f}},
    {TEXT("shock"),     3.f,  -3.f, {12.f, 6.f, -13.f, 0.f},     {12.f, 4.f, -12.f, 0.f}},
    {TEXT("phone"),     0.f,  -4.f, {25.f, 13.f, -15.f, 20.f},   {3.5f, 10.5f, -8.f, 0.f}},   // the left one from the chest
    {TEXT("handsup"),   4.f,   2.f, {7.f, 27.f, 1.f, 0.f},       {7.f, 27.f, 1.f, 0.f}},
    {TEXT("kneel"),   -26.f, -12.f, {36.f, 10.f, -30.f, 0.f},    {38.f, 8.f, -32.f, 0.f}},    // from the chest, as the next
    {TEXT("prone"),     5.f,  -5.f, {9.f, 7.f, 13.f, 0.f},       {7.f, 8.f, 14.f, 0.f}},      // flat on his front; from the head
    {TEXT("hide"),    -16.f,   4.f, {32.f, 15.f, -2.f, 0.f},     {30.f, 17.f, -8.f, 0.f}},
    {TEXT("cringe"),  -42.f, -16.f, {7.f, 11.f, 7.f, 0.f},       {6.f, 12.f, 7.f, 0.f}},      // on a chair; from the head
    {TEXT("carry"),     0.f,   0.f, {},                          {}},                          // from the shoulder down
    {TEXT("lean"),      5.f,   0.f, {15.f, -13.f, -16.f, 35.f},  {20.f, -5.f, -20.f, 35.f}},  // crossed, or as with the pockets
};

struct FWork
{
    FCompactPose& Pose;
    const FBoneContainer& Required;
    const int32* Bones;

    FCompactPoseBoneIndex At(int32 Part) const { return FCompactPoseBoneIndex(Bones[Part]); }
    FTransform InMesh(FCompactPoseBoneIndex Bone) const
    {
        FTransform Out = Pose[Bone];
        for (FCompactPoseBoneIndex Up = Required.GetParentBoneIndex(Bone); Up.IsValid(); Up = Required.GetParentBoneIndex(Up)) Out *= Pose[Up];
        return Out;
    }
    FVector Place(int32 Part) const { return InMesh(At(Part)).GetLocation(); }
    FQuat Above(int32 Part) const
    {
        const FCompactPoseBoneIndex Up = Required.GetParentBoneIndex(At(Part));
        return Up.IsValid() ? InMesh(Up).GetRotation() : FQuat::Identity;
    }
    // About an axis of the mesh, not of the bone.
    void Turn(int32 Part, const FQuat& By)
    {
        const FQuat Base = Above(Part);
        FTransform& Local = Pose[At(Part)];
        Local.SetRotation((Base.Inverse() * By * Base * Local.GetRotation()).GetNormalized());
    }
    void Face(int32 Part, const FQuat& InTheMesh) { Pose[At(Part)].SetRotation((Above(Part).Inverse() * InTheMesh).GetNormalized()); }
    // One joint of a finger: from its rest it bends by so much towards the palm.
    void Bend(FCompactPoseBoneIndex Bone, const FQuat& Hand, const PalmPose::FHandShape& Its, double Degrees)
    {
        const FCompactPoseBoneIndex Up = Required.GetParentBoneIndex(Bone);
        const FQuat Base = Up.IsValid() ? InMesh(Up).GetRotation() : FQuat::Identity;
        const FQuat By(Hand.RotateVector(-Its.Thumb), FMath::DegreesToRadians(Degrees));
        Pose[Bone].SetRotation((Base.Inverse() * By * Base * Required.GetRefPoseTransform(Bone).GetRotation()).GetNormalized());
    }
    void Tilt(int32 Part, double Degrees) { Turn(Part, FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Degrees))); }

    // Two bones and a goal for the end of them; the joint between goes to the side of Pole. Upper, the one after it, and the one after that.
    void Reach(int32 Upper, const FVector& Goal, const FVector& Pole)
    {
        const FVector From = Place(Upper), Joint = Place(Upper + 1), Tip = Place(Upper + 2);
        const double First = FVector::Distance(From, Joint), Second = FVector::Distance(Joint, Tip);
        if (First < 1. || Second < 1.) return;
        const FVector Way = (Goal - From).GetSafeNormal();
        if (Way.IsNearlyZero()) return;
        const double Length = FMath::Clamp(FVector::Distance(Goal, From), FMath::Abs(First - Second) + .5, (First + Second) * .995);
        const double Along = (First * First + Length * Length - Second * Second) / (2. * Length);
        FVector Side = FVector::VectorPlaneProject(Pole, Way).GetSafeNormal();
        if (Side.IsNearlyZero()) Side = FVector::VectorPlaneProject(FVector::YAxisVector, Way).GetSafeNormal();
        const FVector Bend = From + Way * Along + Side * FMath::Sqrt(FMath::Max(0., First * First - Along * Along));
        Turn(Upper, FQuat::FindBetweenNormals((Joint - From).GetSafeNormal(), (Bend - From).GetSafeNormal()));
        const FVector Now = Place(Upper + 1);
        Turn(Upper + 1, FQuat::FindBetweenNormals((Place(Upper + 2) - Now).GetSafeNormal(), (From + Way * Length - Now).GetSafeNormal()));
    }
    // The palm turns half with the forearm and half with the wrist, as an arm does.
    void Hand(bool bRight, const FVector& Goal, const FVector& Elbow, double Down)
    {
        const int32 Upper = bRight ? ArmR : ArmL;
        Reach(Upper, Goal, Elbow);
        if (FMath::Abs(Down) < 1.) return;
        const FVector Axis = (Place(Upper + 2) - Place(Upper + 1)).GetSafeNormal();
        const FQuat Half(Axis, FMath::DegreesToRadians(Down * (bRight ? .5 : -.5)));
        Turn(Upper + 1, Half);
        Turn(Upper + 2, Half);
    }
};

// The frightened. Each of them is places for the hip, the feet and the hands, so that one goes over into the next. Always the left one first.
struct FPlight
{
    FVector Hip, Feet[2], Knees[2];
    FVector Hands[2], Elbows[2], Fingers[2], Thumbs[2];
    double Turns[2] = {0., 0.};
    double Lies = 0.;               // so many degrees the hip is tipped to the front: who throws himself down lies flat
    bool bPalms = false;            // Fingers and Thumbs say how the hands are held, else they go on from the forearm
    bool bRightOnly = false;        // of the left hand they say nothing
};

// Who makes himself small goes down on one knee, or sits on his heels: each has his way.
bool IsOnKnee(EPalmPose Kind, float Seed) { return Kind == EPalmPose::Kneel || (Kind == EPalmPose::Cower && Seed < .55f); }

// Who runs with an arm over his head runs with the other one. 0: the left is free, 1: the right, -1: he has both up there.
int32 FreeArm(EPalmPose Kind, float Seed) { return Kind != EPalmPose::Shield || Seed < .34f ? -1 : Seed < .67f ? 0 : 1; }

void LegsOf(EPalmPose Kind, const FVector& Hip, const FVector* Feet, double T, float Seed, FPlight& Out)
{
    const double Middle = (Feet[0].Y + Feet[1].Y) * .5;
    Out.Hip = Hip;
    for (int32 S = 0; S < 2; ++S)
    {
        Out.Feet[S] = Feet[S];
        Out.Knees[S] = FVector(S ? -.3 : .3, 1., .1);
    }
    switch (Kind)
    {
    case EPalmPose::Cower:
    {
        const double Shakes = .4 * FMath::Sin(T * 31.);
        for (int32 S = 0; S < 2; ++S) Out.Feet[S].X = Hip.X + (Feet[S].X - Hip.X) * .62;       // he stood with his legs apart
        if (IsOnKnee(Kind, Seed))
        {
            Out.Hip = FVector(Hip.X, Middle - 7., 46. + Shakes);
            Out.Feet[0] += FVector(1., 21., 0.);
            Out.Feet[1] = FVector(Out.Feet[1].X, Middle - 41., 14.);
            Out.Knees[0] = FVector(.12, 1., .2);
            Out.Knees[1] = FVector(0., .5, -1.);
        }
        else
        {
            Out.Hip = FVector(Hip.X, Middle - 17., 34. + Shakes);
            Out.Feet[0].Y += 5.;
            Out.Feet[1].Y -= 6.;
            for (int32 S = 0; S < 2; ++S) Out.Knees[S] = FVector(S ? -.1 : .1, 1., .15);
        }
        break;
    }
    case EPalmPose::Prone:      // the feet behind him on their toes, one knee drawn up a little: each has his way
    {
        const double Shakes = .35 * FMath::Sin(T * 29.), Drawn = Seed < .3f ? 0. : 10. + 22. * Seed;
        const int32 Bent = Seed < .65f ? 0 : 1;
        Out.Lies = 85.;
        Out.Hip = FVector(Hip.X, Middle + 6., 15. + Shakes);
        for (int32 S = 0; S < 2; ++S)
        {
            Out.Feet[S] = FVector(Hip.X + (S ? -1. : 1.) * (S == Bent ? 17. + .45 * Drawn : 13.), Out.Hip.Y - 83. + (S == Bent ? Drawn : 0.), 13.);
            Out.Knees[S] = S == Bent ? FVector(S ? -1. : 1., 0., -.15) : FVector(S ? -.4 : .4, 0., -1.);
        }
        break;
    }
    case EPalmPose::Hide:    Out.Hip = FVector(Hip.X, Middle - 13., 44. + 2. * FMath::Sin(T * 1.1)); break;
    case EPalmPose::Flinch:  Out.Hip += FVector(0., -3., -10.); break;
    case EPalmPose::Shield:  Out.Hip.Z -= 6.; break;
    case EPalmPose::Shock:   Out.Hip += FVector(0., -3., -2.); break;
    case EPalmPose::HandsUp: Out.Hip.Z -= 3.; break;
    case EPalmPose::Kneel:      // on the right knee, the foot behind it on its toes
        Out.Hip = FVector(Hip.X, Middle - 4., 47.);
        Out.Feet[0] += FVector(2., 25., 0.);
        Out.Feet[1] = FVector(Feet[1].X, Middle - 39., 14.);
        Out.Knees[1] = FVector(0., .5, -1.);
        break;
    default: break;
    }
}

void HandsOf(EPalmPose Kind, const FVector& Chest, const FVector& Skull, double T, FPlight& Out)
{
    const FHow& Its = How[int32(Kind)];
    const FVector& From = Kind == EPalmPose::Kneel || Kind == EPalmPose::Hide ? Chest : Skull;
    // Said for the left one; the right one is its mirror.
    const auto Both = [](FVector* Pair, const FVector& Left) { Pair[0] = Left; Pair[1] = FVector(-Left.X, Left.Y, Left.Z); };
    Out.Hands[0] = From + FVector(Its.Left.Out, Its.Left.Front, Its.Left.Up);
    Out.Hands[1] = From + FVector(-Its.Right.Out, Its.Right.Front, Its.Right.Up);
    Both(Out.Elbows, FVector(1., -.4, -.6));
    Out.Turns[0] = Its.Left.Turn;
    Out.Turns[1] = Its.Right.Turn;
    Out.bPalms = Kind == EPalmPose::Flinch || Kind == EPalmPose::Shock || Kind == EPalmPose::HandsUp || Kind == EPalmPose::Kneel || Kind == EPalmPose::Hide;
    Out.bRightOnly = false;
    const auto OnHead = [&](double Side, double Front, double Up, double Rises)      // both palms on the back of the head
    {
        if (!PalmPose::Hands()) return;
        Both(Out.Hands, FVector(Side, Front, Up));
        for (FVector& Hand : Out.Hands) Hand += Skull;
        Both(Out.Fingers, FVector(-.9, -.3, Rises));
        Both(Out.Thumbs, FVector(.3, -.95, 0.));
        Out.bPalms = true;
    };
    switch (Kind)
    {
    case EPalmPose::Cower:
        if (PalmPose::Hands()) Both(Out.Elbows, FVector(.8, .45, -.4));
        OnHead(14.5, 7., 14., .3);
        break;
    case EPalmPose::Flinch:         // the palms against it
        Both(Out.Elbows, FVector(.8, .3, -1.));
        Both(Out.Fingers, FVector(-.3, .25, .9));
        Both(Out.Thumbs, FVector(-1., 0., 0.));
        break;
    case EPalmPose::Shield:
        Both(Out.Elbows, FVector(1., .5, -.2));
        break;
    case EPalmPose::Prone:          // over the back of the head, the elbows on the ground
        Both(Out.Elbows, FVector(1., .35, -.5));
        OnHead(12., 9.5, 12., .15);
        break;
    case EPalmPose::Shock:          // over the mouth
        Both(Out.Elbows, FVector(.6, -.1, -1.));
        Both(Out.Fingers, FVector(-.5, -.1, .85));
        Both(Out.Thumbs, FVector(1., 0., 0.));
        break;
    case EPalmPose::HandsUp:
        Both(Out.Elbows, FVector(1., -.1, -.7));
        Both(Out.Fingers, FVector(-.08, .1, 1.));
        Both(Out.Thumbs, FVector(-1., 0., 0.));
        for (FVector& Hand : Out.Hands) Hand.Z += .5 * FMath::Sin(T * 23.);
        break;
    case EPalmPose::Phone:          // the other hand says it with him
        Out.Hands[0] = Chest + FVector(Its.Left.Out + 5. * FMath::Sin(T * 3.1), Its.Left.Front + 4. * FMath::Sin(T * 4.3 + 1.), Its.Left.Up + 6. * FMath::Sin(T * 5.9) * FMath::Sin(T * 1.3));
        Out.Turns[0] += 20. * FMath::Sin(T * 2.3);
        Out.Elbows[1] = FVector(-.75, .35, -1.);
        if (!PalmPose::Hands()) break;
        Out.Hands[1] = Skull + FVector(-15.6, 2.5, -7.6);       // room for the phone between the palm and the ear
        Out.Elbows[1] = FVector(-.45, .6, -.7);
        Out.Fingers[1] = FVector(.16, .1, .97);
        Out.Thumbs[1] = FVector(.08, -.97, .12);
        Out.bPalms = Out.bRightOnly = true;
        break;
    case EPalmPose::Kneel:          // to who lies there
    {
        const double Shakes = 3. * FMath::Sin(T * 7.) * FMath::SmoothStep(.1, .5, FMath::Sin(T * .9));
        for (FVector& Hand : Out.Hands) Hand += FVector(0., Shakes, .5 * Shakes);
        Both(Out.Fingers, FVector(-.15, .85, -.5));
        Both(Out.Thumbs, FVector(-1., 0., 0.));
        break;
    }
    case EPalmPose::Hide:           // flat against what he hides behind
        Both(Out.Elbows, FVector(.9, -.2, -1.));
        Both(Out.Fingers, FVector(0., .35, .94));
        Both(Out.Thumbs, FVector(-1., 0., 0.));
        break;
    default: break;
    }
}

// Up within Rise seconds from Start, there for Stays, and down again. T within its round.
double Lift(double T, double Start, double Rise, double Stays)
{
    return FMath::SmoothStep(0., Rise, T - Start) * (1. - FMath::SmoothStep(0., Rise * 1.2, T - Start - Rise - Stays));
}
}

const TCHAR* PalmPose::Name(EPalmPose Kind) { return How[int32(Kind)].Name; }

bool PalmPose::Grips() { return CVarGrip.GetValueOnAnyThread() != 0; }
bool PalmPose::Hands() { return CVarHands.GetValueOnAnyThread() != 0; }

bool PalmPose::Shape(const FVector& Index, const FVector& Middle, const FVector& Pinky, FHandShape& Out)
{
    Out.Root = Middle;
    Out.Fingers = Middle.GetSafeNormal();
    Out.Thumb = FVector::VectorPlaneProject(Index - Pinky, Out.Fingers).GetSafeNormal();
    return Middle.Size() > 3. && !Out.Thumb.IsNearlyZero();
}

void FPalmPoseLayer::Take(FPalmPoseAsk& Ask, float Dt)
{
    Dt = FMath::Clamp(Dt, 0.f, .25f);
    const FHow& Its = How[int32(Ask.Kind)];
    if (Ask.Kind == EPalmPose::Sit && Ask.ChairPhase >= 0.f)
    {
        if (Now.ChairPhase < 0.f || Now.Kind != EPalmPose::Sit) { Age = 0.f; bChairFirst = true; bClipFeet = false; }
        else Age += Dt;
        Now = Ask;
        Ask.ClipLeft = ClipFeet[0];
        Ask.ClipRight = ClipFeet[1];
        Ask.bClipFeet = bClipFeet;
        Weight = FMath::Min(1.f, Ask.ChairPhase);
        Arms = Holder = Change = 1.f;
        Tells = 0.f;
        Lean = Its.Lean;
        Nod = Its.Nod;
        return;
    }
    if (Ask.bAtOnce)
    {
        Ask.bAtOnce = false;
        Now = Ask;
        Weight = Ask.Kind == EPalmPose::None ? 0.f : 1.f;
        Arms = Holder = Change = 1.f;
        Age = 0.f;
        Lean = Its.Lean;
        Nod = Its.Nod;
        return;
    }
    if (Ask.Kind == EPalmPose::None && Now.Kind == EPalmPose::None) { Weight = 0.f; return; }

    const float Rush = FMath::Max(Ask.Rush, .1f);
    const bool bSame = Ask.Kind == Now.Kind, bOver = !bSame && PalmPose::Frights(Ask.Kind) && PalmPose::Frights(Now.Kind);
    const bool bStays = bSame || bOver || (PalmPose::Sits(Ask.Kind) && PalmPose::Sits(Now.Kind));        // from one way to sit to the other only the arms change
    // All the way down to the ground, or up from it, takes longer. Down he is in some six tenths of a second: in a third of a second not even a stone falls so far.
    const bool bDrops = Ask.Kind == EPalmPose::Prone && Now.Kind == EPalmPose::Prone && (Change < 1.f || Weight < 1.f);
    const float Falls = bDrops ? .3f : Now.Kind == EPalmPose::Prone || (bOver && Ask.Kind == EPalmPose::Prone) || (Change < 1.f && Before == EPalmPose::Prone) ? .5f : 1.f;
    if (bStays) Weight = FMath::Min(1.f, Weight + Dt * (Ask.Kind == EPalmPose::Lean ? 1.3f : 2.5f) * Rush * Falls);
    else
    {
        Weight = FMath::Max(0.f, Weight - Dt * (Now.Kind == EPalmPose::Coffee || Now.Kind == EPalmPose::Chat || Now.Kind == EPalmPose::Carry ? 4.f : Now.Kind == EPalmPose::Lean ? 1.6f : 2.8f) * Rush * Falls);
        if (Weight <= 0.f)
        {
            Now = Ask;
            Age = 0.f;
            Lean = Its.Lean;
            Nod = Its.Nod;
            Change = 1.f;
        }
    }
    Change = FMath::Min(1.f, Change + Dt * 2.6f * Rush * Falls);
    if (bOver && Change >= 1.f)
    {
        Before = Now.Kind;
        Now = Ask;
        Change = 0.f;
    }
    const bool bOwn = Ask.bGesture && PalmPose::Sits(Now.Kind) && CVarSitTalk.GetValueOnGameThread() != 0;
    Tells = FMath::FInterpConstantTo(Tells, (bOwn && Now.Kind != EPalmPose::SitRead) || (Ask.bTells && Ask.Kind == EPalmPose::Carry && Now.Kind == EPalmPose::Carry) ? 1.f : 0.f, Dt, 1.8f);
    Arms = FMath::FInterpConstantTo(Arms, (Ask.bGesture && !bOwn) || (bStays && !bSame && !bOver) ? 0.f : 1.f, Dt, 5.f * Rush);
    const bool bHoldsOn = (Now.Kind == EPalmPose::Umbrella || Now.Kind == EPalmPose::Coffee || Now.Kind == EPalmPose::Tray || Now.Kind == EPalmPose::Carry) && CVarHoldOn.GetValueOnGameThread() != 0;
    Holder = bHoldsOn ? FMath::FInterpConstantTo(Holder, 1.f, Dt, 5.f) : Arms;
    if (bStays && !bSame && !bOver && Arms <= 0.f) { Now = Ask; Age = 0.f; }
    if (Ask.Kind == Now.Kind) { Now.SeatZ = Ask.SeatZ; Now.TableZ = Ask.TableZ; Now.Behind = Ask.Behind; Now.Seed = Ask.Seed; }
    Lean = FMath::FInterpTo(Lean, How[int32(Now.Kind)].Lean, Dt, 3.f * Rush);
    Nod = FMath::FInterpTo(Nod, Ask.bGesture ? 0.f : How[int32(Now.Kind)].Nod, Dt, 4.f * Rush);
    Age += Dt;
}

// The player and the lounge chair, from the first step to the backrest. The
// clip underneath still breathes; its shifts of weight must not twist a pelvis
// that rests on a cushion. Measured on the Marina chair with the outfit's mesh.
void FPalmPoseLayer::EvaluateChair(FPoseContext& Output)
{
    FWork W{Output.Pose, Output.Pose.GetBoneContainer(), Bones};
    const auto MoveHip = [&W](const FVector& To)
    {
        const FCompactPoseBoneIndex Up = W.Required.GetParentBoneIndex(W.At(Pelvis));
        W.Pose[W.At(Pelvis)].SetTranslation(Up.IsValid() ? W.InMesh(Up).InverseTransformPosition(To) : To);
    };
    const auto Smooth = [](double X) { return FMath::SmoothStep(0., 1., X); };

    ClipFeet[0] = FVector3f(W.Place(FootL));
    ClipFeet[1] = FVector3f(W.Place(FootR));
    bClipFeet = true;
    FVector Hip = W.Place(Pelvis);
    if (bChairFirst)
    {
        ChairDrop = Now.ChairHip > 1.f ? FMath::Clamp(float(Hip.Z) - Now.ChairHip, -4.f, 9.f) : 0.f;
        bChairFirst = false;
    }
    Hip.Z -= ChairDrop + Now.ChairBob;
    MoveHip(Hip);

    static constexpr int32 Trunk[] = {Pelvis, Spine1, Spine3, Neck, Head};
    FTransform Was[UE_ARRAY_COUNT(Trunk)];
    for (int32 I = 0; I < UE_ARRAY_COUNT(Trunk); ++I) Was[I] = W.Pose[W.At(Trunk[I])];
    const FQuat Soles[2] = {W.InMesh(W.At(FootL)).GetRotation(), W.InMesh(W.At(FootR)).GetRotation()};
    const double Dip = FMath::Clamp(double(Now.ChairPhase), 0., 1.), Down = Smooth(Dip / .92), Rests = Smooth(Now.ChairRelax);

    // Where he ends up: square to the chair, and then back against it.
    MoveHip(FVector(0., -6., Now.SeatZ + 9.));
    W.Turn(Pelvis, FQuat::FindBetweenVectors(W.Place(LegL) - W.Place(LegR), FVector::XAxisVector));
    W.Tilt(Pelvis, 22. * Rests);
    W.Tilt(Spine1, 8. * Rests);
    W.Tilt(Spine3, 6. * Rests);
    W.Turn(Spine3, FQuat::FindBetweenVectors(W.Place(ArmL) - W.Place(ArmR), FVector::XAxisVector));
    W.Tilt(Neck, -10. * Rests);
    W.Tilt(Head, -10. * Rests);
    for (int32 I = 0; I < UE_ARRAY_COUNT(Trunk); ++I)
    {
        FTransform& Local = W.Pose[W.At(Trunk[I])];
        const FTransform Will = Local;
        Local.Blend(Was[I], Will, float(Down));
    }
    // The weight stays over the feet until the cushion takes it.
    const double Over = Smooth(Dip / .9), Bow = 4. * Over * (1. - Over);
    if (Bow > .001)
    {
        W.Tilt(Pelvis, -10. * Bow);
        W.Tilt(Spine1, -11. * Bow);
        W.Tilt(Spine3, -6. * Bow);
        W.Tilt(Neck, 9. * Bow);
        W.Tilt(Head, 6. * Bow);
    }
    const auto About = [](double Degrees) { return FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Degrees)); };
    if (FMath::Abs(Now.ChairLead) > .05f)
    {
        W.Turn(Spine3, About(Now.ChairLead * .45));
        W.Turn(Head, About(Now.ChairLead * .55));
    }

    // Both ankles are where the steps have put them, whatever the pelvis does.
    const FVector3f* const Ankles[2] = {&Now.StepLeft, &Now.StepRight};
    const float Turns[2] = {Now.StepTurnLeft, Now.StepTurnRight};
    for (int32 S = 0; S < 2; ++S)
    {
        const double Side = S ? -1. : 1.;
        const FVector Knee = About(Turns[S] * .5).RotateVector(FVector(Side * FMath::Lerp(.25, .1, Down), 1., .3));
        W.Reach(S ? LegR : LegL, FVector(*Ankles[S]), Knee);
        W.Face(S ? FootR : FootL, About(Turns[S]) * Soles[S]);
    }

    // The palms come down onto the thighs from above. The wrist is higher than
    // the knuckles, so nothing of the hand has to go through the trousers.
    const double Lay = Smooth((Dip - .15) / .6);
    if (Lay <= 0.) return;
    for (int32 S = 0; S < 2; ++S)
    {
        const double Side = S ? -1. : 1.;
        const int32 Arm = S ? ArmR : ArmL, Fore = Arm + 1, Wrist = Arm + 2;
        const FVector Thigh = W.Place(S ? LegR : LegL), Shin = W.Place(S ? ShinR : ShinL);
        const FVector Along = (Shin - Thigh).GetSafeNormal(), Above = FVector::VectorPlaneProject(FVector::ZAxisVector, Along).GetSafeNormal();
        const FVector Hand = W.Place(Wrist), Goal = FMath::Lerp(Thigh, Shin, .45) + Above * 14.7 + FVector(Side, 0., 0.);
        const double Arc = 4. * Lay * (1. - Lay);
        const FVector Natural = (W.Place(Fore) - (W.Place(Arm) + Hand) * .5).GetSafeNormal();
        W.Reach(Arm, FMath::Lerp(Hand, Goal, Lay) + FVector(Side * 6., 0., 10.) * Arc, FMath::Lerp(Natural, FVector(Side, -.4, -.6), Lay));
        if (!bPalms) continue;
        const PalmPose::FHandShape& Its = S ? RightHand : LeftHand;
        const FVector Points = Along + FVector(-.2 * Side, 0., 0.) + Above * .1, Thumb = FVector(-Side, -.2, 0.) - Above * .15;
        const FQuat Will = FRotationMatrix::MakeFromXZ(Points, Thumb).ToQuat() * FRotationMatrix::MakeFromXZ(Its.Fingers, Its.Thumb).ToQuat().Inverse();
        W.Face(Wrist, FQuat::Slerp(W.InMesh(W.At(Wrist)).GetRotation(), Will, Lay));
    }
}

void FPalmPoseLayer::Evaluate(FPoseContext& Output)
{
    const bool bChair = Now.Kind == EPalmPose::Sit && Now.ChairPhase >= 0.f;
    if ((!bChair && Weight <= .001f) || Now.Kind == EPalmPose::None) return;
    static_assert(Parts == PartCount);
    const FBoneContainer& Required = Output.Pose.GetBoneContainer();
    if (!bLooked || Serial != Required.GetSerialNumber())
    {
        static const TArray<FName> Names = [] { TArray<FName> Out; for (const TCHAR* Each : PartNames) Out.Add(Each); return Out; }();
        bLooked = bWhole = true;
        Serial = Required.GetSerialNumber();
        for (int32 I = 0; I < Parts; ++I)
        {
            const int32 Index = Required.GetPoseBoneIndexForBoneName(Names[I]);
            Bones[I] = Index == INDEX_NONE ? INDEX_NONE : Required.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index)).GetInt();
            bWhole &= Bones[I] != INDEX_NONE;
        }
        // The fingers of the right hand; the coarse models of far people have none.
        static const FName Joints[4][3] = {{TEXT("index_01_r"), TEXT("index_02_r"), TEXT("index_03_r")}, {TEXT("middle_01_r"), TEXT("middle_02_r"), TEXT("middle_03_r")},
            {TEXT("ring_01_r"), TEXT("ring_02_r"), TEXT("ring_03_r")}, {TEXT("pinky_01_r"), TEXT("pinky_02_r"), TEXT("pinky_03_r")}};
        bFingers = bWhole;
        FVector Roots[4];
        for (int32 F = 0; F < 4; ++F)
            for (int32 J = 0; J < 3; ++J)
            {
                const int32 Index = Required.GetPoseBoneIndexForBoneName(Joints[F][J]);
                const FCompactPoseBoneIndex Bone = Index == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Required.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
                Fingers[F][J] = Bone.IsValid() ? Bone.GetInt() : INDEX_NONE;
                bFingers &= Bone.IsValid();
                if (J > 0 || !Bone.IsValid() || !bWhole) continue;
                FTransform InHand = FTransform::Identity;
                for (FCompactPoseBoneIndex Up = Bone; Up.IsValid() && Up.GetInt() != Bones[HandR]; Up = Required.GetParentBoneIndex(Up)) InHand *= Required.GetRefPoseTransform(Up);
                Roots[F] = InHand.GetLocation();
            }
        bFingers = bFingers && PalmPose::Shape(Roots[0], Roots[1], Roots[3], RightHand);
        // Of the left hand only how it lies: who puts his hands up shows both palms.
        static const FName Others[3] = {TEXT("index_01_l"), TEXT("middle_01_l"), TEXT("pinky_01_l")};
        bPalms = bFingers;
        for (int32 F = 0; F < 3 && bPalms; ++F)
        {
            const int32 Index = Required.GetPoseBoneIndexForBoneName(Others[F]);
            const FCompactPoseBoneIndex Bone = Index == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Required.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
            bPalms = Bone.IsValid();
            FTransform InHand = FTransform::Identity;
            for (FCompactPoseBoneIndex Up = Bone; Up.IsValid() && Up.GetInt() != Bones[HandL]; Up = Required.GetParentBoneIndex(Up)) InHand *= Required.GetRefPoseTransform(Up);
            Roots[F] = InHand.GetLocation();
        }
        bPalms = bPalms && PalmPose::Shape(Roots[0], Roots[1], Roots[2], LeftHand);
    }
    if (!bWhole) return;
    if (bChair) { EvaluateChair(Output); return; }

    FWork W{Output.Pose, Required, Bones};
    FTransform Was[Parts];
    for (int32 I = 0; I < Parts; ++I) Was[I] = Output.Pose[W.At(I)];

    const FHow& Its = How[int32(Now.Kind)];
    const double T = Age + Now.Seed * 40.;
    const bool bSits = PalmPose::Sits(Now.Kind), bFright = PalmPose::Frights(Now.Kind);
    const double Into = bFright && Change < 1.f ? FMath::SmoothStep(0., 1., double(Change)) : 1.;       // from the fright before
    FPlight Plight, Earlier;

    // The hip and the legs.
    const auto MoveHip = [&W](const FVector& To)
    {
        const FCompactPoseBoneIndex Up = W.Required.GetParentBoneIndex(W.At(Pelvis));
        W.Pose[W.At(Pelvis)].SetTranslation(Up.IsValid() ? W.InMesh(Up).InverseTransformPosition(To) : To);
    };
    const FQuat Soles[2] = {W.InMesh(W.At(FootL)).GetRotation(), W.InMesh(W.At(FootR)).GetRotation()};
    if (bSits)
    {
        const double Tuck = Now.Kind == EPalmPose::SitTable || (Now.Kind == EPalmPose::Cringe && Now.TableZ > 1.f) ? -8. : 0.;       // under the chair rather than into the leg of the table
        const bool bCross = Now.TableZ < 1.f && Now.Seed < .36f && Now.Kind != EPalmPose::Cringe;       // with a table there is no room for the knee
        MoveHip(FVector(0., -6., Now.SeatZ + 9.));
        W.Reach(LegL, FVector(12., 40. + Tuck + 6. * Now.Seed, 9.), FVector(.25, 1., .3));
        W.Face(FootL, Soles[0]);
        if (bCross)
        {
            // The right ankle on the left knee.
            W.Reach(LegR, W.Place(ShinL) + FVector(-1., 3., 9.), FVector(-1., .45, .25));
        }
        else
        {
            W.Reach(LegR, FVector(-12., 44. + Tuck - 8. * Now.Seed, 9.), FVector(-.25, 1., .3));
            W.Face(FootR, Soles[1]);
        }
    }
    else if (bFright)
    {
        const FVector Feet[2] = {W.Place(FootL), W.Place(FootR)}, Hip = W.Place(Pelvis);
        LegsOf(Now.Kind, Hip, Feet, T, Now.Seed, Plight);
        if (Into < 1.)
        {
            LegsOf(Before, Hip, Feet, T, Now.Seed, Earlier);
            Plight.Hip = FMath::Lerp(Earlier.Hip, Plight.Hip, Into);
            Plight.Lies = FMath::Lerp(Earlier.Lies, Plight.Lies, Into);
            for (int32 S = 0; S < 2; ++S)
            {
                Plight.Feet[S] = FMath::Lerp(Earlier.Feet[S], Plight.Feet[S], Into);
                Plight.Knees[S] = FMath::Lerp(Earlier.Knees[S], Plight.Knees[S], Into);
            }
        }
        MoveHip(Plight.Hip);
        if (Plight.Lies > 0.) W.Tilt(Pelvis, -Plight.Lies);
        W.Reach(LegL, Plight.Feet[0], Plight.Knees[0]);
        W.Reach(LegR, Plight.Feet[1], Plight.Knees[1]);
        const FQuat Toes(FVector::XAxisVector, FMath::DegreesToRadians(-1.5 * Plight.Lies));
        W.Face(FootL, Toes * Soles[0]);
        if (!IsOnKnee(Now.Kind, Now.Seed)) W.Face(FootR, Toes * Soles[1]);
    }
    else if (Now.Kind == EPalmPose::Sway || Now.Kind == EPalmPose::Guitar)
    {
        const FVector Feet[2] = {W.Place(FootL), W.Place(FootR)}, Hip = W.Place(Pelvis);
        const double Beat = Now.Kind == EPalmPose::Guitar ? 1.2 : 1.7;
        MoveHip(Hip + FVector((Now.Kind == EPalmPose::Guitar ? 2.2 : 5.) * FMath::Sin(T * UE_DOUBLE_PI * Beat * .5), 0., -3. - FMath::Abs(FMath::Sin(T * UE_DOUBLE_PI * Beat))));
        W.Reach(LegL, Feet[0], FVector(.3, 1., .1));
        W.Reach(LegR, Feet[1], FVector(-.3, 1., .1));
        W.Face(FootL, Soles[0]);
        W.Face(FootR, Soles[1]);
    }
    else if (Now.Kind == EPalmPose::Lean)       // the hip and the shoulders at the wall, one foot a step before it; the sole of the other one is flat against the wall, too, or it stands beside the first
    {
        const double Hip = W.Place(Pelvis).Z, Floor = FMath::Min(W.Place(FootL).Z, W.Place(FootR).Z), Wall = -FMath::Clamp(double(Now.Behind), 26., 64.), Side = Now.Seed < .5f ? 1. : -1.;
        const int32 Stands = Side > 0. ? 0 : 1, Rests = 1 - Stands, Legs[2] = {LegL, LegR}, Ends[2] = {FootL, FootR};
        const bool bUp = FMath::Frac(Now.Seed * 13.f) < .7f;
        MoveHip(FVector(2.5 * Side, Wall + 18.5, Hip - 5.5));
        W.Reach(Legs[Stands], FVector(8. * Side, Wall + 38.5, Floor), FVector(.15 * Side, 1., .1));
        W.Face(Ends[Stands], Soles[Stands]);
        W.Reach(Legs[Rests], bUp ? FVector(-9. * Side, Wall + 10.5, 41.) : FVector(-11. * Side, Wall + 42., Floor), FVector(-.3 * Side, 1., .2));
        W.Face(Ends[Rests], bUp ? FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-84.)) * Soles[Rests] : Soles[Rests]);
    }

    // The back and the head.
    double Back = Lean, Up = Nod;
    if (bSits) Back += .9 * FMath::Sin(T * 1.35);
    const double Round = 8. + 7. * Now.Seed, In = FMath::Fmod(T, Round);
    const bool bDrinks = Now.Kind == EPalmPose::SitTable || Now.Kind == EPalmPose::Coffee;
    const double Talks = bSits || Now.Kind == EPalmPose::Carry ? FMath::SmoothStep(0., 1., double(Tells)) : 0., Sip = bDrinks ? Lift(In, Round - 3.4, .75, 1.1) * (1. - Talks) * (Now.Kind == EPalmPose::Coffee ? double(Arms) : 1.) : 0.;
    Up += 9. * Sip + 3. * Talks * FMath::Sin(T * 5.3) * FMath::Sin(T * 1.9);
    if (Now.Kind == EPalmPose::Lean) Up -= 3.4 * FMath::Abs(FMath::Sin(T * UE_DOUBLE_PI * .85)) * FMath::SmoothStep(-.3, .3, FMath::Sin(T * .23));       // for a while his head goes with the music
    if (FMath::Abs(Back) > .05)
    {
        W.Tilt(Spine1, Back * .6);
        W.Tilt(Spine3, Back * .4);
    }
    const bool bTucks = Now.Kind == EPalmPose::Cower || Now.Kind == EPalmPose::Cringe || Now.Kind == EPalmPose::Flinch || Now.Kind == EPalmPose::Shield || Now.Kind == EPalmPose::Prone;      // the head goes with the back
    const double HeadTurn = Up - (bTucks ? 0. : Back * .8);
    if (FMath::Abs(HeadTurn) > .05)
    {
        W.Tilt(Neck, HeadTurn * .4);
        W.Tilt(Head, HeadTurn * .6);
    }

    // The arms.
    const FVector Chest = W.Place(Spine5), Skull = W.Place(Head);
    FVector ElbowL(1., -.4, -.6), ElbowR(-1., -.4, -.6);       // to that side the elbows go
    const auto Of = [](const FVector& From, const FWrist& H, bool bRight) { return From + FVector(bRight ? -H.Out : H.Out, H.Front, H.Up); };
    FVector Left = Of(Chest, Its.Left, false), Right = Of(Chest, Its.Right, true);
    double TurnL = Its.Left.Turn, TurnR = Its.Right.Turn;
    bool bLeft = true, bRight = true;
    // Where the left hand points when it does not just go on from the forearm, and its thumb; the right one is its mirror.
    FVector Points = FVector::ZeroVector, Thumbs(0., .1, 1.);
    const bool bHands = PalmPose::Hands();
    const auto Folds = [&]      // one forearm above the other before the chest, and a hand on each arm
    {
        if (!bHands) return;
        Left = Chest + FVector(-6.4, 21.5, -16.);
        Right = Chest + FVector(6.2, 22.5, -25.);
        ElbowL = FVector(.65, .1, -.75);
        ElbowR = FVector(-.65, .1, -.75);
        TurnL = TurnR = 0.;
        Points = FVector(-.92, -.38, .09);
    };
    const auto Pocket = [&]     // the wrists at the seams of the trousers, the hands down in there
    {
        if (!bHands) return;
        Left = W.Place(Pelvis) + FVector(16.5, 1.5, -.5);
        Right = W.Place(Pelvis) + FVector(-16.5, 1.5, -.5);
        Points = FVector(-.22, .12, -.97);
        Thumbs = FVector(0., 1., .1);
    };
    switch (Now.Kind)
    {
    case EPalmPose::Crossed:
        Folds();
        break;
    case EPalmPose::Sit:
        Left = FMath::Lerp(W.Place(LegL), W.Place(ShinL), .55) + FVector(1., 0., 11.);
        Right = Now.TableZ < 1.f && Now.Seed < .36f ? FMath::Lerp(W.Place(LegR), W.Place(ShinR), .6) + FVector(2., 2., 11.) : FMath::Lerp(W.Place(LegR), W.Place(ShinR), .55) + FVector(-1., 0., 11.);
        TurnL = TurnR = 72.;
        break;
    case EPalmPose::SitTable:
        if (Now.TableZ > 1.f) { Left.Z = Now.TableZ + 4.; Right.Z = Now.TableZ + 6.; }
        else       // the table is too far off: the other hand lies on the leg
        {
            Left = FMath::Lerp(W.Place(LegL), W.Place(ShinL), .55) + FVector(1., 0., 11.);
            TurnL = 72.;
        }
        Right = FMath::Lerp(Right, Skull + FVector(-7., PalmPose::Grips() ? 13.5 : 16., -8.), Sip);
        ElbowR = FVector(-.55, -.1, -1.);
        break;
    case EPalmPose::Coffee:
        bLeft = false;
        Right = FMath::Lerp(Right, Skull + FVector(-7., PalmPose::Grips() ? 13.5 : 16., -8.), Sip);
        ElbowR = FVector(-.55, -.3, -1.);
        break;
    case EPalmPose::SitRead:
    case EPalmPose::Read:
    {
        const double Leaf = Lift(FMath::Fmod(T, 12.), 10.6, .4, .1);
        Right += FVector(7., -3., 3.) * Leaf;
        const double Sinks = 1.2 * FMath::Sin(T * .7);
        Left.Z += Sinks;
        Right.Z += Sinks;
        break;
    }
    case EPalmPose::Photo:
    {
        const double Aims = Lift(FMath::Fmod(T, 6.4), .4, .5, 2.7);
        Left = FMath::Lerp(Left, Skull + FVector(7., 18., 0.), Aims);
        Right = FMath::Lerp(Right, Skull + FVector(-7., 18., 0.), Aims);
        ElbowL = FVector(.6, -.2, -1.);
        ElbowR = FVector(-.6, -.2, -1.);
        break;
    }
    case EPalmPose::Hips:
        Left = Of(W.Place(Pelvis), Its.Left, false);
        Right = Of(W.Place(Pelvis), Its.Right, true);
        if (bHands) { Left += FVector(5., -2., 3.); Right += FVector(-5., -2., 3.); }       // it is the fingers that lie on the hips: three fifths of each hand were inside of them
        ElbowL = FVector(1., -.7, .1);
        ElbowR = FVector(-1., -.7, .1);
        break;
    case EPalmPose::Pockets:
        Left = Of(W.Place(Pelvis), Its.Left, false);
        Right = Of(W.Place(Pelvis), Its.Right, true);
        ElbowL = FVector(.8, -1., 0.);
        ElbowR = FVector(-.8, -1., 0.);
        Pocket();
        break;
    case EPalmPose::Lean:           // the elbows stay before the wall
        if (FMath::Frac(Now.Seed * 7.f) < .5f) { Folds(); break; }
        Left = Of(W.Place(Pelvis), How[int32(EPalmPose::Pockets)].Left, false);
        Right = Of(W.Place(Pelvis), How[int32(EPalmPose::Pockets)].Right, true);
        TurnL = TurnR = 0.;
        ElbowL = FVector(1., .1, 0.);
        ElbowR = FVector(-1., .1, 0.);
        Pocket();
        break;
    case EPalmPose::OneHip:
        bLeft = false;
        Right = Of(W.Place(Pelvis), Its.Right, true);
        if (bHands) Right += FVector(-5., -2., 3.);
        ElbowR = FVector(-1., -.7, .1);
        break;
    case EPalmPose::Chat:           // one hand says it with him and now and then both; the arm that rests swings with the walk
    {
        const bool bWithLeft = Now.Seed < .5f;
        const double Joins = FMath::SmoothStep(.35, .8, FMath::Sin(T * .83 + 2.)), OfLeft = bWithLeft ? 1. : Joins, OfRight = bWithLeft ? Joins : 1.;
        Left = FMath::Lerp(W.Place(HandL), Left + FVector(6. * FMath::Sin(T * 3.3), 6. * FMath::Sin(T * 4.6 + 1.), 9. * FMath::Sin(T * 5.7) * FMath::Sin(T * 1.3)), OfLeft);
        Right = FMath::Lerp(W.Place(HandR), Right + FVector(6. * FMath::Sin(T * 3.1 + 2.), 6. * FMath::Sin(T * 4.4), 9. * FMath::Sin(T * 5.3 + 1.) * FMath::Sin(T * 1.2)), OfRight);
        ElbowL = FMath::Lerp((W.Place(ForeL) - W.Place(ArmL)).GetSafeNormal(), FVector(.55, -.6, -1.), OfLeft);
        ElbowR = FMath::Lerp((W.Place(ForeR) - W.Place(ArmR)).GetSafeNormal(), FVector(-.55, -.6, -1.), OfRight);
        TurnL *= OfLeft;
        TurnR *= OfRight;
        break;
    }
    case EPalmPose::Point:
        bLeft = false;
        Right += FVector(1.5 * FMath::Sin(T * 2.1), 0., 2.5 * FMath::Sin(T * 1.7));
        ElbowR = FVector(-.5, 0., -1.);
        break;
    case EPalmPose::Clap:
    {
        const double Apart = 5. + 5. * FMath::Cos(T * 2. * UE_DOUBLE_PI * 3.2);
        if (bHands)
        {
            Left = Chest + FVector(3., 27., -9.);
            Right = Chest + FVector(-3., 27., -9.);
            Points = FVector(.02, .78, .62);
            Thumbs = FVector(0., -.62, .78);
        }
        Left.X += Apart;
        Right.X -= Apart;
        break;
    }
    case EPalmPose::Guitar:
        Right.Z += 5. * FMath::Sin(T * 2. * UE_DOUBLE_PI * 2.4);
        Left += FVector(5., 0., 2.6) * FMath::SmoothStep(.35, .65, FMath::Frac(T * .3) < .5 ? FMath::Frac(T * .3) * 2. : 2. - FMath::Frac(T * .3) * 2.);       // up the neck, which rises
        ElbowR = FVector(-1., -.15, -.45);      // over the edge of the guitar, not through it
        break;
    case EPalmPose::Sway:
        Left.Z += 4. * FMath::Sin(T * UE_DOUBLE_PI * 1.7);
        Right.Z -= 4. * FMath::Sin(T * UE_DOUBLE_PI * 1.7);
        break;
    case EPalmPose::Tray:
    case EPalmPose::Umbrella:
    case EPalmPose::Push:
        bLeft = false;
        ElbowR = FVector(-.6, -.2, -1.);
        break;
    case EPalmPose::Carry:      // the weight pulls the arm straight; it still swings with his steps, but less. What he has to say he says with the other hand
    {
        const FWrist& Says = How[int32(EPalmPose::Chat)].Left;
        bLeft = Talks > 0.;
        Left = FMath::Lerp(W.Place(HandL), Of(Chest, Says, false) + FVector(6. * FMath::Sin(T * 3.3), 6. * FMath::Sin(T * 4.6 + 1.), 9. * FMath::Sin(T * 5.7) * FMath::Sin(T * 1.3)), Talks);
        ElbowL = FMath::Lerp((W.Place(ForeL) - W.Place(ArmL)).GetSafeNormal(), FVector(.55, -.6, -1.), Talks);
        TurnL = Says.Turn * Talks;
        const FVector Shoulder = W.Place(ArmR), Elbow = W.Place(ForeR), Wrist = W.Place(HandR);
        const double Long = FVector::Distance(Shoulder, Elbow) + FVector::Distance(Elbow, Wrist);
        Right = Shoulder + FVector(-14.5, 2. + .4 * (Wrist.Y - Shoulder.Y), -.945 * Long);       // clear of his leg, and wide trousers still touched the radio at 11.5
        ElbowR = FVector(-.45, -1., 0.);
        break;
    }
    case EPalmPose::Cringe:
        Left = Of(Skull, Its.Left, false) + FVector(0., 0., .5 * FMath::Sin(T * 29.));
        Right = Of(Skull, Its.Right, true) + FVector(0., 0., .5 * FMath::Sin(T * 29. + 1.));
        if (!bHands) break;
        Left = Skull + FVector(14.5, 7., 14. + .5 * FMath::Sin(T * 29.));
        Right = Skull + FVector(-14.5, 7., 14. + .5 * FMath::Sin(T * 29. + 1.));
        ElbowL = FVector(.8, .45, -.4);
        ElbowR = FVector(-.8, .45, -.4);
        Points = FVector(-.9, -.3, .3);
        Thumbs = FVector(.3, -.95, 0.);
        break;
    default: break;
    }
    if (bFright)
    {
        // An arm that is free stays where the run has it.
        const auto Frees = [&W](int32 Arm, FPlight& Of)
        {
            if (Arm < 0) return;
            Of.Hands[Arm] = W.Place(Arm ? HandR : HandL);
            Of.Elbows[Arm] = (W.Place(Arm ? ForeR : ForeL) - W.Place(Arm ? ArmR : ArmL)).GetSafeNormal();
            Of.Turns[Arm] = 0.;
        };
        HandsOf(Now.Kind, Chest, Skull, T, Plight);
        Frees(FreeArm(Now.Kind, Now.Seed), Plight);
        if (Into < 1.)
        {
            HandsOf(Before, Chest, Skull, T, Earlier);
            Frees(FreeArm(Before, Now.Seed), Earlier);
        }
        const auto Between = [Into](const FVector& A, const FVector& B) { return Into < 1. ? FMath::Lerp(A, B, Into) : B; };
        Left = Between(Earlier.Hands[0], Plight.Hands[0]);
        Right = Between(Earlier.Hands[1], Plight.Hands[1]);
        ElbowL = Between(Earlier.Elbows[0], Plight.Elbows[0]);
        ElbowR = Between(Earlier.Elbows[1], Plight.Elbows[1]);
        TurnL = FMath::Lerp(Earlier.Turns[0], Plight.Turns[0], Into);
        TurnR = FMath::Lerp(Earlier.Turns[1], Plight.Turns[1], Into);
    }
    if (Talks > 0. && bSits)
    {
        // The free hand says it with him; the other one stays where it is, or joins in a little if it holds nothing.
        const FVector Beats(5. * FMath::Sin(T * 3.1), 4. * FMath::Sin(T * 4.3 + 1.), 5. * FMath::Sin(T * 5.9) * FMath::Sin(T * 1.3));
        Left = FMath::Lerp(Left, Chest + FVector(15., 29., -8.) + Beats, Talks);
        TurnL = FMath::Lerp(TurnL, 25. + 20. * FMath::Sin(T * 2.3), Talks);
        if (Now.Kind == EPalmPose::Sit)
        {
            const double Joins = Talks * (.35 + .35 * FMath::Sin(T * .9));
            Right = FMath::Lerp(Right, Chest + FVector(-14. + Beats.Y, 27., -11. + Beats.X), Joins);
            TurnR = FMath::Lerp(TurnR, 25., Joins);
        }
    }
    if (bLeft) W.Hand(false, Left, ElbowL, TurnL);
    if (bRight) W.Hand(true, Right, ElbowR, TurnR);
    if (bPalms && !Points.IsZero())
        for (int32 S = 0; S < 2; ++S)
        {
            const PalmPose::FHandShape& Hand = S ? RightHand : LeftHand;
            const FVector Side(S ? -1. : 1., 1., 1.);
            W.Face(S ? HandR : HandL, FRotationMatrix::MakeFromXZ(Points * Side, Thumbs * Side).ToQuat() * FRotationMatrix::MakeFromXZ(Hand.Fingers, Hand.Thumb).ToQuat().Inverse());
        }
    if (bFright && bPalms && (Plight.bPalms || (Into < 1. && Earlier.bPalms)))
        for (int32 S = 0; S < 2; ++S)
        {
            const int32 Part = S ? HandR : HandL;
            const PalmPose::FHandShape& Hand = S ? RightHand : LeftHand;
            const FQuat Is = W.InMesh(W.At(Part)).GetRotation(), Rest = FRotationMatrix::MakeFromXZ(Hand.Fingers, Hand.Thumb).ToQuat().Inverse();
            const auto Held = [&](const FPlight& Each) { return Each.bPalms && (S == 1 || !Each.bRightOnly) ? FRotationMatrix::MakeFromXZ(Each.Fingers[S], Each.Thumbs[S]).ToQuat() * Rest : Is; };
            W.Face(Part, Into < 1. ? FQuat::Slerp(Held(Earlier), Held(Plight), Into) : Held(Plight));
        }

    // Round what he holds: the thumb is up, the palm looks inwards; when he drinks the thumb comes to his face.
    FTransform Joints[4][3];
    const bool bHangs = Now.Kind == EPalmPose::Carry, bHolds = bFingers && (bDrinks || bHangs || Now.Kind == EPalmPose::Umbrella) && PalmPose::Grips(), bPoints = bFingers && Now.Kind == EPalmPose::Point;
    if (bHolds || bPoints)
        for (int32 F = 0; F < 4; ++F) for (int32 J = 0; J < 3; ++J) Joints[F][J] = Output.Pose[FCompactPoseBoneIndex(Fingers[F][J])];
    if (bPoints)
    {
        const FQuat Is = W.InMesh(W.At(HandR)).GetRotation();
        for (int32 F = 1; F < 4; ++F)
            for (int32 J = 0; J < 3; ++J) W.Bend(FCompactPoseBoneIndex(Fingers[F][J]), Is, RightHand, 66. + 4. * F);
    }
    if (bHolds)
    {
        const FVector Fore = (W.Place(HandR) - W.Place(ForeR)).GetSafeNormal();
        // With a bag the fingers hang down and the thumb looks to the front.
        const FVector Goes = (Fore + (bHangs ? FVector(0., 0., -1.) : FVector(.12, .25, 0.))).GetSafeNormal(), Thumb = bHangs ? FVector(.2, 1., 0.) : FMath::Lerp(FVector(0., 0., 1.), FVector(0., -1., .35), Sip);
        const FQuat Will = FRotationMatrix::MakeFromXZ(Goes, Thumb).ToQuat() * FRotationMatrix::MakeFromXZ(RightHand.Fingers, RightHand.Thumb).ToQuat().Inverse();
        W.Face(HandR, Will);
        static constexpr double Cup[3] = {34., 46., 30.}, Handle[3] = {58., 78., 45.};
        for (int32 F = 0; F < 4; ++F)
            for (int32 J = 0; J < 3; ++J) W.Bend(FCompactPoseBoneIndex(Fingers[F][J]), Will, RightHand, (bDrinks ? Cup : Handle)[J] + 3. * F);
    }

    const float Whole = FMath::SmoothStep(0.f, 1.f, Weight), ForArms = Whole * FMath::SmoothStep(0.f, 1.f, Arms), ForRight = Whole * FMath::SmoothStep(0.f, 1.f, Holder);
    for (int32 I = 0; I < Parts; ++I)
    {
        const float Alpha = I < ArmL || I > HandR ? Whole : I == ArmR || I == ForeR || I == HandR ? ForRight : ForArms;
        if (Alpha >= .999f) continue;
        FTransform& Local = Output.Pose[W.At(I)];
        const FTransform Will = Local;
        Local.Blend(Was[I], Will, Alpha);
    }
    if ((bHolds || bPoints) && ForRight < .999f)
        for (int32 F = 0; F < 4; ++F)
            for (int32 J = 0; J < 3; ++J)
            {
                FTransform& Local = Output.Pose[FCompactPoseBoneIndex(Fingers[F][J])];
                const FTransform Will = Local;
                Local.Blend(Joints[F][J], Will, ForRight);
            }
}

// To find the right places for the hands while the game runs; what is right goes into the table above.
static FAutoConsoleCommand GPalmPoseTuneCommand(TEXT("palm.Life.Pose.Tune"),
    TEXT("palm.Life.Pose.Tune <pose> left|right <front> <out> <up> <turn>: where a hand belongs in a pose, cm from the chest and degrees. palm.Life.Pose.Tune <pose> body <lean> <nod>. For tests; the log says what is in force."),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
    {
        for (FHow& Each : How)
        {
            if (Args.Num() < 1 || !Args[0].Equals(Each.Name, ESearchCase::IgnoreCase)) continue;
            const auto Number = [&Args](int32 I, float Else) { return Args.IsValidIndex(I) ? FCString::Atof(*Args[I]) : Else; };
            if (Args.Num() > 3 && Args[1] == TEXT("body")) { Each.Lean = Number(2, Each.Lean); Each.Nod = Number(3, Each.Nod); }
            else if (Args.Num() > 4)
            {
                FWrist& Its = Args[1] == TEXT("left") ? Each.Left : Each.Right;
                Its = {Number(2, 0.f), Number(3, 0.f), Number(4, 0.f), Number(5, Its.Turn)};
            }
            UE_LOG(LogTemp, Display, TEXT("PALM_LIFE pose %s lean=%.0f nod=%.0f left=(%.0f,%.0f,%.0f turn %.0f) right=(%.0f,%.0f,%.0f turn %.0f)"), Each.Name, Each.Lean, Each.Nod,
                Each.Left.Front, Each.Left.Out, Each.Left.Up, Each.Left.Turn, Each.Right.Front, Each.Right.Out, Each.Right.Up, Each.Right.Turn);
            return;
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_LIFE pose: no such one"));
    }));
