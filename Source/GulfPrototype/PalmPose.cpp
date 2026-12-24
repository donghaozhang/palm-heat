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

// Up within Rise seconds from Start, there for Stays, and down again. T within its round.
double Lift(double T, double Start, double Rise, double Stays)
{
    return FMath::SmoothStep(0., Rise, T - Start) * (1. - FMath::SmoothStep(0., Rise * 1.2, T - Start - Rise - Stays));
}
}

const TCHAR* PalmPose::Name(EPalmPose Kind) { return How[int32(Kind)].Name; }

bool PalmPose::Grips() { return CVarGrip.GetValueOnAnyThread() != 0; }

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
    if (Ask.bAtOnce)
    {
        Ask.bAtOnce = false;
        Now = Ask;
        Weight = Ask.Kind == EPalmPose::None ? 0.f : 1.f;
        Arms = Holder = 1.f;
        Age = 0.f;
        Lean = Its.Lean;
        Nod = Its.Nod;
        return;
    }
    if (Ask.Kind == EPalmPose::None && Now.Kind == EPalmPose::None) { Weight = 0.f; return; }

    const bool bSame = Ask.Kind == Now.Kind, bStays = bSame || (PalmPose::Sits(Ask.Kind) && PalmPose::Sits(Now.Kind));        // from one way to sit to the other only the arms change
    if (bStays) Weight = FMath::Min(1.f, Weight + Dt * 2.5f);
    else
    {
        Weight = FMath::Max(0.f, Weight - Dt * (Now.Kind == EPalmPose::Coffee ? 4.f : 2.8f));
        if (Weight <= 0.f)
        {
            Now = Ask;
            Age = 0.f;
            Lean = Its.Lean;
            Nod = Its.Nod;
        }
    }
    const bool bOwn = Ask.bGesture && PalmPose::Sits(Now.Kind) && CVarSitTalk.GetValueOnGameThread() != 0;
    Tells = FMath::FInterpConstantTo(Tells, bOwn && Now.Kind != EPalmPose::SitRead ? 1.f : 0.f, Dt, 1.8f);
    Arms = FMath::FInterpConstantTo(Arms, (Ask.bGesture && !bOwn) || (bStays && !bSame) ? 0.f : 1.f, Dt, 5.f);
    const bool bHoldsOn = (Now.Kind == EPalmPose::Umbrella || Now.Kind == EPalmPose::Coffee || Now.Kind == EPalmPose::Tray) && CVarHoldOn.GetValueOnGameThread() != 0;
    Holder = bHoldsOn ? FMath::FInterpConstantTo(Holder, 1.f, Dt, 5.f) : Arms;
    if (bStays && !bSame && Arms <= 0.f) { Now = Ask; Age = 0.f; }
    if (Ask.Kind == Now.Kind) { Now.SeatZ = Ask.SeatZ; Now.TableZ = Ask.TableZ; Now.Seed = Ask.Seed; }
    Lean = FMath::FInterpTo(Lean, How[int32(Now.Kind)].Lean, Dt, 3.f);
    Nod = FMath::FInterpTo(Nod, Ask.bGesture ? 0.f : How[int32(Now.Kind)].Nod, Dt, 4.f);
    Age += Dt;
}

void FPalmPoseLayer::Evaluate(FPoseContext& Output)
{
    if (Weight <= .001f || Now.Kind == EPalmPose::None) return;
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
    }
    if (!bWhole) return;

    FWork W{Output.Pose, Required, Bones};
    FTransform Was[Parts];
    for (int32 I = 0; I < Parts; ++I) Was[I] = Output.Pose[W.At(I)];

    const FHow& Its = How[int32(Now.Kind)];
    const double T = Age + Now.Seed * 40.;
    const bool bSits = PalmPose::Sits(Now.Kind);

    // The hip and the legs.
    const auto MoveHip = [&W](const FVector& To)
    {
        const FCompactPoseBoneIndex Up = W.Required.GetParentBoneIndex(W.At(Pelvis));
        W.Pose[W.At(Pelvis)].SetTranslation(Up.IsValid() ? W.InMesh(Up).InverseTransformPosition(To) : To);
    };
    const FQuat Soles[2] = {W.InMesh(W.At(FootL)).GetRotation(), W.InMesh(W.At(FootR)).GetRotation()};
    if (bSits)
    {
        const double Tuck = Now.Kind == EPalmPose::SitTable ? -8. : 0.;       // under the chair rather than into the leg of the table
        const bool bCross = Now.TableZ < 1.f && Now.Seed < .36f;       // with a table there is no room for the knee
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
    else if (Now.Kind == EPalmPose::Sway || Now.Kind == EPalmPose::Cower || Now.Kind == EPalmPose::Guitar)
    {
        const FVector Feet[2] = {W.Place(FootL), W.Place(FootR)}, Hip = W.Place(Pelvis);
        const double Beat = Now.Kind == EPalmPose::Guitar ? 1.2 : 1.7;
        if (Now.Kind == EPalmPose::Cower) MoveHip(FVector(Hip.X, (Feet[0].Y + Feet[1].Y) * .5 - 14., 36. + .4 * FMath::Sin(T * 31.)));
        else MoveHip(Hip + FVector((Now.Kind == EPalmPose::Guitar ? 2.2 : 5.) * FMath::Sin(T * UE_DOUBLE_PI * Beat * .5), 0., -3. - FMath::Abs(FMath::Sin(T * UE_DOUBLE_PI * Beat))));
        W.Reach(LegL, Feet[0], FVector(.3, 1., .1));
        W.Reach(LegR, Feet[1], FVector(-.3, 1., .1));
        W.Face(FootL, Soles[0]);
        W.Face(FootR, Soles[1]);
    }

    // The back and the head.
    double Back = Lean, Up = Nod;
    if (bSits) Back += .9 * FMath::Sin(T * 1.35);
    const double Round = 8. + 7. * Now.Seed, In = FMath::Fmod(T, Round);
    const bool bDrinks = Now.Kind == EPalmPose::SitTable || Now.Kind == EPalmPose::Coffee;
    const double Talks = bSits ? FMath::SmoothStep(0., 1., double(Tells)) : 0., Sip = bDrinks ? Lift(In, Round - 3.4, .75, 1.1) * (1. - Talks) * (Now.Kind == EPalmPose::Coffee ? double(Arms) : 1.) : 0.;
    Up += 9. * Sip + 3. * Talks * FMath::Sin(T * 5.3) * FMath::Sin(T * 1.9);
    if (FMath::Abs(Back) > .05)
    {
        W.Tilt(Spine1, Back * .6);
        W.Tilt(Spine3, Back * .4);
    }
    const double HeadTurn = Up - (Now.Kind == EPalmPose::Cower ? 0. : Back * .8);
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
    switch (Now.Kind)
    {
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
        ElbowL = FVector(1., -.7, .1);
        ElbowR = FVector(-1., -.7, .1);
        break;
    case EPalmPose::Pockets:
        Left = Of(W.Place(Pelvis), Its.Left, false);
        Right = Of(W.Place(Pelvis), Its.Right, true);
        ElbowL = FVector(.8, -1., 0.);
        ElbowR = FVector(-.8, -1., 0.);
        break;
    case EPalmPose::OneHip:
        bLeft = false;
        Right = Of(W.Place(Pelvis), Its.Right, true);
        ElbowR = FVector(-1., -.7, .1);
        break;
    case EPalmPose::Clap:
    {
        const double Apart = 5. + 5. * FMath::Cos(T * 2. * UE_DOUBLE_PI * 3.2);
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
    case EPalmPose::Cower:
        Left = Of(Skull, Its.Left, false);
        Right = Of(Skull, Its.Right, true);
        break;
    default: break;
    }
    if (Talks > 0.)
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

    // Round what he holds: the thumb is up, the palm looks inwards; when he drinks the thumb comes to his face.
    FTransform Joints[4][3];
    const bool bHolds = bFingers && (bDrinks || Now.Kind == EPalmPose::Umbrella) && PalmPose::Grips();
    if (bHolds)
    {
        for (int32 F = 0; F < 4; ++F) for (int32 J = 0; J < 3; ++J) Joints[F][J] = Output.Pose[FCompactPoseBoneIndex(Fingers[F][J])];
        const FVector Fore = (W.Place(HandR) - W.Place(ForeR)).GetSafeNormal();
        const FVector Goes = (Fore + FVector(.12, .25, 0.)).GetSafeNormal(), Thumb = FMath::Lerp(FVector(0., 0., 1.), FVector(0., -1., .35), Sip);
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
    if (bHolds && ForRight < .999f)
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
