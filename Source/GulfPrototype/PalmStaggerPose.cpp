#include "PalmStaggerPose.h"

namespace
{
FVector StaggerFlat(const FVector& V, const FVector& Normal) { return V - Normal * FVector::DotProduct(V, Normal); }
FQuat StaggerAbout(const FVector& Axis, double Degrees) { return FQuat(Axis, FMath::DegreesToRadians(Degrees)); }

// The top goes that way.
FQuat StaggerTip(const FVector2D& Way)
{
    const double Size = Way.Size();
    return Size < 1.e-4 ? FQuat::Identity : StaggerAbout(FVector(-Way.Y / Size, Way.X / Size, 0.), Size);
}

double StaggerAngle(const FVector& From, const FVector& To, const FVector& About)
{
    return FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(From, To), About), FVector::DotProduct(From, To));
}

// Two bones and what hangs on them, so that the end comes to a place. Neither bone is wrung: the hinge turns with the plane they lie in. The joint between them does not go under Above.
void StaggerBend(FTransform& Upper, FTransform& Lower, FTransform& End, const FVector& To, const FVector& Pole, const FVector& Front, double Above)
{
    const FVector Root = Upper.GetLocation(), OldUpper = Lower.GetLocation() - Root, OldLower = End.GetLocation() - Lower.GetLocation();
    const double Long = OldUpper.Size(), Short = OldLower.Size();
    if (Long < 1. || Short < 1.) return;
    const FVector Way = To - Root;
    const double Far = FMath::Clamp(Way.Size(), FMath::Abs(Long - Short) + .5, (Long + Short) * .998);
    const FVector Along = Way.GetSafeNormal(1.e-6, -FVector::UpVector);
    FVector Out = StaggerFlat(Pole, Along).GetSafeNormal();
    if (Out.IsNearlyZero()) Out = StaggerFlat(Front, Along).GetSafeNormal();
    if (Out.IsNearlyZero()) return;
    const double Cos = FMath::Clamp((Long * Long + Far * Far - Short * Short) / (2. * Long * Far), -1., 1.), Sin = FMath::Sqrt(FMath::Max(0., 1. - Cos * Cos));
    const FVector Middle = Root + Along * (Long * Cos), Top = StaggerFlat(FVector::UpVector, Along);
    if (const double High = Long * Sin * Top.Size(); High > .1 && Middle.Z + Out.Z * Long * Sin < Above)
    {
        // Round the line from root to end, on the side where it is, until it lies on the ground.
        const FVector Up = Top.GetSafeNormal(), Aside = FVector::CrossProduct(Along, Up);
        const double Rise = FMath::Clamp((Above - Middle.Z) / High, -1., 1.);
        Out = Up * Rise + Aside * (FMath::Sqrt(1. - Rise * Rise) * (FVector::DotProduct(Out, Aside) < 0. ? -1. : 1.));
    }
    const FVector Joint = Middle + Out * (Long * Sin), Tip = Root + Along * Far;
    const FVector Hinge = FVector::CrossProduct(Out, Along).GetSafeNormal();
    FVector Was = FVector::CrossProduct(OldUpper, OldLower);
    if (Was.Size() < .1 * Long * Short) Was = FVector::CrossProduct(Front, OldUpper);
    Was.Normalize();
    const auto Turns = [&Hinge, &Was](const FVector& Old, const FVector& New)
    {
        const FQuat Swing = FQuat::FindBetweenVectors(Old, New);
        const FVector Axis = New.GetSafeNormal();
        return FQuat(Axis, StaggerAngle(StaggerFlat(Swing.RotateVector(Was), Axis), StaggerFlat(Hinge, Axis), Axis)) * Swing;
    };
    Upper.SetRotation((Turns(OldUpper, Joint - Root) * Upper.GetRotation()).GetNormalized());
    Lower.SetRotation((Turns(OldLower, Tip - Joint) * Lower.GetRotation()).GetNormalized());
    Lower.SetLocation(Joint);
    End.SetLocation(Tip);
}
}

void FPalmLimbs::Find(TConstArrayView<FName> Names, TConstArrayView<int32> Parents, TConstArrayView<FTransform> Stands)
{
    static const FName Ours[Count] = {TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05"), TEXT("neck_01"), TEXT("neck_02"), TEXT("head"),
        TEXT("clavicle_l"), TEXT("clavicle_r"), TEXT("upperarm_l"), TEXT("upperarm_r"), TEXT("lowerarm_l"), TEXT("lowerarm_r"), TEXT("hand_l"), TEXT("hand_r"),
        TEXT("thigh_l"), TEXT("thigh_r"), TEXT("calf_l"), TEXT("calf_r"), TEXT("foot_l"), TEXT("foot_r")};
    Parent = TArray<int32>(Parents.GetData(), Parents.Num());
    Is.Init(Count, Names.Num());
    for (int32& B : At) B = INDEX_NONE;
    for (int32 I = 0; I < Names.Num(); ++I)
        for (uint8 K = 0; K < Count; ++K)
            if (Names[I] == Ours[K]) { At[K] = I; Is[I] = K; break; }
    bGood = true;
    for (uint8 K : {uint8(Hip), uint8(Spine1), uint8(Spine2), uint8(Spine3), uint8(Neck1), uint8(Head), uint8(UpperL), uint8(UpperR), uint8(LowerL), uint8(LowerR), uint8(HandL), uint8(HandR),
                    uint8(ThighL), uint8(ThighR), uint8(CalfL), uint8(CalfR), uint8(FootL), uint8(FootR)})
        bGood &= At[K] != INDEX_NONE;
    if (!bGood || Stands.Num() != Names.Num()) { bGood = false; return; }
    TArray<FTransform> Whole;
    Whole.SetNum(Names.Num());
    for (int32 I = 0; I < Names.Num(); ++I) Whole[I] = Parent[I] >= 0 && Parent[I] < I ? Stands[I] * Whole[Parent[I]] : Stands[I];
    for (int32 I = 0; I < 2; ++I) Front[I] = Whole[At[ThighL + I]].GetRotation().UnrotateVector(FVector::YAxisVector);
    static const FName Knuckles[2][3] = {{TEXT("middle_01_l"), TEXT("index_01_l"), TEXT("pinky_01_l")}, {TEXT("middle_01_r"), TEXT("index_01_r"), TEXT("pinky_01_r")}};
    for (int32 I = 0; I < 2; ++I)
    {
        int32 K[3];
        for (int32 J = 0; J < 3; ++J) K[J] = Names.IndexOfByKey(Knuckles[I][J]);
        const FTransform& Hand = Whole[At[HandL + I]];
        const bool bAll = K[0] != INDEX_NONE && K[1] != INDEX_NONE && K[2] != INDEX_NONE;
        const FVector Along = bAll ? (Whole[K[0]].GetLocation() - Hand.GetLocation()).GetSafeNormal() : (Hand.GetLocation() - Whole[At[LowerL + I]].GetLocation()).GetSafeNormal();
        const FVector Out = bAll ? FVector::CrossProduct(Along, Whole[K[1]].GetLocation() - Whole[K[2]].GetLocation()).GetSafeNormal() * (I ? 1. : -1.) : FVector(I ? .66 : -.66, 0., -.75).GetSafeNormal();
        Fingers[I] = Hand.GetRotation().UnrotateVector(Along);
        Palm[I] = Hand.GetRotation().UnrotateVector(Out);
    }
    Leg = FVector::Dist(Whole[At[ThighL]].GetLocation(), Whole[At[CalfL]].GetLocation()) + FVector::Dist(Whole[At[CalfL]].GetLocation(), Whole[At[FootL]].GetLocation());
}

FPalmPoseChange::FPalmPoseChange()
{
    for (FQuat& Q : Turn) Q = FQuat::Identity;
    for (FVector& V : Way) V = FVector::ZeroVector;
}

void FPalmPoseChange::Apply(const FPalmLimbs& L, TArray<FTransform>& Space) const
{
    const int32 Num = FMath::Min(Space.Num(), L.Parent.Num());
    TArray<FTransform, TInlineAllocator<200>> Was;
    Was.Append(Space.GetData(), Num);
    TArray<bool, TInlineAllocator<200>> New;
    New.SetNumZeroed(Num);
    FTransform Held[FPalmLimbs::Count];
    bool bHeld[FPalmLimbs::Count] = {};
    for (int32 I = 0; I < Num; ++I)
    {
        const int32 P = L.Parent[I];
        const uint8 K = L.Is[I];
        if (P < 0 || (!New[P] && K == FPalmLimbs::Count)) continue;
        New[I] = true;
        FTransform T = New[P] ? Was[I].GetRelativeTransform(Was[P]) * Space[P] : Was[I];
        if (K == FPalmLimbs::Count) { Space[I] = T; continue; }
        if (bHeld[K]) { Space[I] = Held[K]; continue; }
        if (K == FPalmLimbs::Hip) T.AddToTranslation(Shift);
        T.SetRotation((Turn[K] * T.GetRotation()).GetNormalized());
        const bool bArm = K >= FPalmLimbs::UpperL && K <= FPalmLimbs::LowerR;
        if (bArm)
        {
            const int32 A = K - FPalmLimbs::UpperL, Next = L.At[K + 2];
            if (WayMuch[A] > .001f)
            {
                const FVector Points = (Was[Next].GetRelativeTransform(Was[I]) * T).GetLocation() - T.GetLocation();
                T.SetRotation((FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenVectors(Points, Way[A]), WayMuch[A]) * T.GetRotation()).GetNormalized());
            }
        }
        const bool bThigh = K == FPalmLimbs::ThighL || K == FPalmLimbs::ThighR, bUpper = K == FPalmLimbs::UpperL || K == FPalmLimbs::UpperR;
        if (bThigh || bUpper)
        {
            const int32 Side = bThigh ? K - FPalmLimbs::ThighL : K - FPalmLimbs::UpperL;
            const FEnd& E = bThigh ? Leg[Side] : Arm[Side];
            if (E.Much > .001f)
            {
                const uint8 Mid = K + 2, Last = K + 4;
                FTransform Joint = Was[L.At[Mid]].GetRelativeTransform(Was[I]) * T, End = Was[L.At[Last]].GetRelativeTransform(Was[L.At[Mid]]) * Joint;
                const FVector Limb = (End.GetLocation() - T.GetLocation()).GetSafeNormal();
                const FVector Front = bThigh ? T.GetRotation().RotateVector(L.Front[Side]) : FVector(0., -1., -.4);
                FVector Out = StaggerFlat(Joint.GetLocation() - T.GetLocation(), Limb);
                const double Trust = FMath::SmoothStep(1.5, 5., Out.Size()) * (FVector::DotProduct(Out, Front) < 0. && Out.Size() < 5. ? 0. : 1.);
                Out = Out.GetSafeNormal() * Trust + StaggerFlat(Front, Limb).GetSafeNormal() * (1. - Trust);
                if (!E.Pole.IsNearlyZero()) Out = FMath::Lerp(Out, E.Pole.GetSafeNormal(), double(E.Much));
                StaggerBend(T, Joint, End, FMath::Lerp(End.GetLocation(), E.To, double(E.Much)), Out, Front, E.Above);
                if (E.SpinMuch > .001f) End.SetRotation(FQuat::Slerp(End.GetRotation(), E.Spin, E.SpinMuch).GetNormalized());
                Held[Mid] = Joint; Held[Last] = End;
                bHeld[Mid] = bHeld[Last] = true;
            }
        }
        Space[I] = T;
    }
}

void PalmBlendPose(const FPalmLimbs& L, const TArray<FTransform>& From, TArray<FTransform>& To, float Much)
{
    const int32 Num = FMath::Min3(From.Num(), To.Num(), L.Parent.Num());
    if (Much >= 1.f) return;
    TArray<FTransform, TInlineAllocator<200>> Goes;
    Goes.Append(To.GetData(), Num);
    for (int32 I = 0; I < Num; ++I)
    {
        const int32 P = L.Parent[I];
        if (P < 0) continue;
        const bool bHip = L.Is[I] == FPalmLimbs::Hip;
        FTransform A = bHip ? From[I] : From[I].GetRelativeTransform(From[P]);
        const FTransform B = bHip ? Goes[I] : Goes[I].GetRelativeTransform(Goes[P]);
        A.SetLocation(FMath::Lerp(A.GetLocation(), B.GetLocation(), double(Much)));
        A.SetRotation(FQuat::Slerp(A.GetRotation(), B.GetRotation(), Much).GetNormalized());
        A.SetScale3D(B.GetScale3D());
        To[I] = bHip ? A : A * To[P];
    }
}

void FPalmStaggerReel::FSpring::Go(float Dt, double Stiff, double Damp, double Fades)
{
    if (Dt <= 0.f) return;
    Goal *= FMath::Exp(-Dt / Fades);
    // In small steps: a late frame must not make it swing up.
    const int32 Parts = FMath::Clamp(FMath::CeilToInt32(Dt * Stiff / .2), 1, 12);
    const double Step = Dt / Parts;
    for (int32 I = 0; I < Parts; ++I)
    {
        By += ((Goal - Now) * Stiff * Stiff - By * 2. * Damp * Stiff) * Step;
        Now += By * Step;
    }
}

void FPalmStaggerReel::Rest()
{
    const float Keep = Shaky;
    *this = FPalmStaggerReel();
    Shaky = Keep;
}

void FPalmStaggerReel::Blow(const FPalmStaggerBlow& B, const FVector& SlideWay)
{
    const double S = B.Power * (1. + .45 * Shaky);
    const FVector2D W(B.Way.X, B.Way.Y);
    const double Turns = FMath::Clamp((B.Point.X * W.Y - B.Point.Y * W.X) * 1.8, -38., 38.) * S;        // about the spine: a shoulder is taken along, the other comes forward
    const bool bAside = FMath::Abs(B.Point.X) > 12.;
    bCalm = false;
    Since = 0.f;
    if (Arms.Now.X < .05 && Arms.Now.Y < .05) ArmsGo = W;
    ArmsWay = W;
    if (B.bWound) Wound = B.Part == FPalmStaggerBlow::Leg ? (B.Point.X > 0. ? 2 : 3) : B.Part == FPalmStaggerBlow::Chest && bAside ? (B.Point.X > 0. ? 0 : 1) : W.Y < -.4 ? 4 : INDEX_NONE;
    switch (B.Part)
    {
    case FPalmStaggerBlow::Head:
        Nod.Goal += W * 34. * S;
        Tip.Goal += W * 23. * S;
        Twist.Goal += FVector2D(-W.X * 10., -W.X * 28.) * S;
        Down.Goal.X += 4.5 * S;
        Arms.Goal.X += .95 * S;
        break;
    case FPalmStaggerBlow::Chest:
        Tip.Goal += W * (bAside ? 22. : 32.) * S;
        Twist.Goal += FVector2D(Turns, -.4 * Turns);
        Down.Goal.X += 5. * S;
        Arms.Goal.X += 1. * S;
        if (bAside) (B.Point.X > 0. ? Flung.Goal.X : Flung.Goal.Y) += 1.2 * S;
        break;
    case FPalmStaggerBlow::Belly:
        // Over the fist, the seat goes back.
        Fold.Goal -= W * (W.Y > .3 ? 20. : 40.) * S;
        Hips.Goal += W * 9. * S;
        Down.Goal.X += 9. * S;
        Arms.Goal += FVector2D(W.Y > .3 ? 1. : .25, W.Y > .3 ? 0. : 1.) * S;
        break;
    case FPalmStaggerBlow::Leg:
        Knee.Goal += (B.Point.X > 0. ? FVector2D(1., 0.) : FVector2D(0., 1.)) * S;
        // Over the leg that gives, with the hand of that side.
        Down.Goal.X += 19. * S;
        Tip.Goal += (FVector2D(B.Point.X > 0. ? 19. : -19., 0.) - W * 8.) * S;
        Fold.Goal += FVector2D(0., 17.) * S;
        Arms.Goal.X += .8 * S;
        break;
    }
    const auto Cap = [](FVector2D& V, double Most) { if (V.Size() > Most) V *= Most / V.Size(); };
    Cap(Nod.Goal, 44.); Cap(Tip.Goal, 42.); Cap(Fold.Goal, 52.); Cap(Hips.Goal, 16.); Cap(Twist.Goal, 44.); Cap(Down.Goal, 25.);
    Arms.Goal.X = FMath::Min(Arms.Goal.X, 1.25); Arms.Goal.Y = FMath::Min(Arms.Goal.Y, 1.2);
    Cap(Flung.Goal, 1.2);
    Knee.Goal.X = FMath::Min(Knee.Goal.X, 1.2); Knee.Goal.Y = FMath::Min(Knee.Goal.Y, 1.2);
    Left += SlideWay * (B.Slide * (1. + .35 * Shaky));
    if (Left.Size() > 110.) Left *= 110. / Left.Size();
}

void FPalmStaggerReel::Pose(const FPalmLimbs& L, const FTransform& Component, float Dt, bool bFree, float HoldsGun, TArray<FTransform>& Space, FVector& Carry)
{
    Carry = FVector::ZeroVector;
    if (bCalm || !L.bGood || Space.Num() < L.Parent.Num()) return;
    Clock += Dt;
    Since += Dt;
    // Down at once, back slowly: he has to get himself up again.
    const double Limps = Wound == 2 || Wound == 3 ? 1.6 : 1.;         // a leg that is hit does not carry him so soon
    Tip.Go(Dt, 15., .72, .40 * Limps);
    Fold.Go(Dt, 14., .8, .55);
    Nod.Go(Dt, 22., .6, .20);
    Hips.Go(Dt, 13., .8, .35);
    Twist.Go(Dt, 15., .7, .34);
    Down.Go(Dt, 12., .75, .46 * Limps);
    Knee.Go(Dt, 16., .8, .34 * Limps);
    Flung.Go(Dt, 17., .75, .30);
    Arms.Go(Dt, 10.5, .8, .5);
    ArmsGo = FMath::Lerp(ArmsWay, ArmsGo, FMath::Exp(-Dt / .07));
    const float Wants = Wound != INDEX_NONE && Since > .16f && Since < 1.5f ? 1.f : 0.f;
    Grip = FMath::Lerp(Wants, Grip, FMath::Exp(-Dt / (Wants > Grip ? .10f : .24f)));

    // The way he goes: from a stand, fast, and out.
    if (Dt > 0.f)
    {
        const FVector Before = Left;
        const double Omega = 2. / .21, X = Omega * Dt, Ease = 1. / (1. + X + .48 * X * X + .235 * X * X * X);
        const FVector Pull = (LeftBy + Left * Omega) * Dt;
        LeftBy = (LeftBy - Pull * Omega) * Ease;
        Left = (Left + Pull) * Ease;
        Carry = Before - Left;
        Carry.Z = 0.;
    }

    FPalmPoseChange C;
    const double Sways = Shaky * Shaky * 7.;
    const FVector2D Sway(FMath::PerlinNoise1D(Clock * 1.1f) * Sways, FMath::PerlinNoise1D(Clock * .9f + 17.3f) * Sways);
    const FVector2D Back = Tip.Now + Sway, Over = Fold.Now;
    const FVector2D Whip = -(Tip.By + Fold.By * .5) * .045;                      // the head comes after the chest
    const double Shoulders = Twist.Now.X;
    C.Turn[FPalmLimbs::Hip] = StaggerTip(Back * .22 + Over * .24) * StaggerAbout(FVector::UpVector, Shoulders * .15) * StaggerAbout(FVector::YAxisVector, (Knee.Now.X - Knee.Now.Y) * 7.);
    C.Turn[FPalmLimbs::Spine1] = StaggerTip(Back * .14 + Over * .20) * StaggerAbout(FVector::UpVector, Shoulders * .15);
    C.Turn[FPalmLimbs::Spine2] = StaggerTip(Back * .18 + Over * .20) * StaggerAbout(FVector::UpVector, Shoulders * .2);
    C.Turn[FPalmLimbs::Spine3] = StaggerTip(Back * .18 + Over * .16) * StaggerAbout(FVector::UpVector, Shoulders * .25);
    C.Turn[FPalmLimbs::Spine4] = StaggerTip(Back * .16 + Over * .10) * StaggerAbout(FVector::UpVector, Shoulders * .25);
    C.Turn[FPalmLimbs::Spine5] = StaggerTip(Back * .12 + Over * .10);
    const FVector2D Bows = Nod.Now + Whip.GetClampedToMaxSize(16.) - Back * .25;
    const double Face = Twist.Now.Y - Shoulders * .35;
    C.Turn[FPalmLimbs::Neck1] = StaggerTip(Bows * .34) * StaggerAbout(FVector::UpVector, Face * .3);
    C.Turn[FPalmLimbs::Neck2] = StaggerTip(Bows * .28) * StaggerAbout(FVector::UpVector, Face * .3);
    C.Turn[FPalmLimbs::Head] = StaggerTip(Bows * .38) * StaggerAbout(FVector::UpVector, Face * .4);

    // Arms out, the one he falls away from higher; before him when he goes backwards or forwards. And they row.
    const double Out = FMath::Clamp(FMath::Max(Arms.Now.X, Shaky * .45), 0., 1.) * (1. - .7 * HoldsGun), Holds = FMath::Clamp(Arms.Now.Y, 0., 1.) * (1. - HoldsGun);
    for (int32 I = 0; I < 2; ++I)
    {
        const double Sign = I ? -1. : 1., Away = -ArmsGo.X * Sign, Rows = Clock * 9.5 + I * 2.2;
        FVector Upper(Sign * (.95 - .25 * FMath::Abs(ArmsGo.Y)), .10 + .55 * FMath::Abs(ArmsGo.Y) + .16 * FMath::Sin(Rows), -.38 + .42 * Away + .16 * FMath::Max(0., -ArmsGo.Y) + .20 * FMath::Cos(Rows));
        FVector Lower = Upper * .75 + FVector(0., .55, .30 + .2 * Away);
        const FVector Belt = Space[L.At[FPalmLimbs::Spine2]].GetLocation();
        double Much = Out * FMath::Lerp(1., .72, FMath::Max(0., -Away));
        if (const double Torn = FMath::Clamp(I ? Flung.Now.Y : Flung.Now.X, 0., 1.); Torn > .01)
        {
            // Along with the shoulder, the forearm after it.
            const FVector Along(ArmsGo.X + Sign * .35, ArmsGo.Y, -.25);
            Upper = FMath::Lerp(Upper.GetSafeNormal(), Along.GetSafeNormal(), Torn);
            Lower = FMath::Lerp(Lower.GetSafeNormal(), (Along * .5 + FVector(Sign * .5, 0., -.7)).GetSafeNormal(), Torn);
            Much = FMath::Max(Much, Torn * (1. - .4 * HoldsGun));
        }
        C.Way[I] = Upper.GetSafeNormal();
        C.Way[2 + I] = Lower.GetSafeNormal();
        C.WayMuch[I] = float(Much * .92 * (1. - Holds));
        C.WayMuch[2 + I] = float(Much * .85 * (1. - Holds));
        if (Holds > .01)
        {
            // Both hands to where it hurts.
            const FVector Turned = StaggerTip(Over * .55).RotateVector(FVector(Sign * 5., 19. - I * 2.5, 3. + I * 4.));
            C.Arm[I].To = Belt + FVector(Hips.Now.X, Hips.Now.Y, -Down.Now.X) + Turned;
            C.Arm[I].Pole = FVector(Sign * .9, -.35, -.5);
            C.Arm[I].Much = float(Holds * .95);
        }
    }

    const double Gives = FMath::Max(Knee.Now.X, Knee.Now.Y);
    C.Shift = FVector(Hips.Now.X, Hips.Now.Y, -FMath::Max(0., Down.Now.X) - 4. * Shaky);
    C.Shift += FVector((Knee.Now.X - Knee.Now.Y) * 5., 0., 0.);

    // The shoes. Where they are in the world they stay; the one that is furthest from where it should carry him steps.
    const FTransform After(Component.GetRotation(), Component.GetLocation() + Carry, Component.GetScale3D());
    const FVector HipAt = Space[L.At[FPalmLimbs::Hip]].GetLocation();
    FVector Want[2];
    FQuat WantSpin[2];
    for (int32 I = 0; I < 2; ++I)
    {
        const FTransform Ankle = Space[L.At[FPalmLimbs::FootL + I]] * After;
        Want[I] = Ankle.GetLocation();
        WantSpin[I] = Ankle.GetRotation();
        if (!bPlanted) { Feet[I].At = Want[I]; Feet[I].Spin = WantSpin[I]; Feet[I].U = -1.f; }
    }
    if (!bPlanted) { bPlanted = true; Planted = bFree ? 0.f : 1.f; }
    Planted = FMath::Clamp(Planted + (bFree ? -Dt / .16f : Dt / .10f), 0.f, 1.f);
    const FVector Ahead = After.TransformVector(FVector(Back.X, Back.Y, 0.)) * .35;                  // under where he hangs over
    const bool bMoving = Left.SizeSquared() > 9. || Back.Size() > 6. || Gives > .3;
    const bool bUp[2] = {Feet[0].U >= 0.f, Feet[1].U >= 0.f};
    if (Planted > 0.f && !bFree)
    {
        int32 Next = INDEX_NONE;
        double Worst = bMoving ? 11. : 3.5;
        for (int32 I = 0; I < 2; ++I)
        {
            if (bUp[I] || (bUp[1 - I] && Feet[1 - I].U < .72f)) continue;
            const FVector Goes = Want[I] + Left - Feet[I].At, Stance = After.TransformVector(Space[L.At[FPalmLimbs::FootL + I]].GetLocation() - HipAt);
            const double Leads = FVector::DotProduct(Stance.GetSafeNormal2D(), Left.GetSafeNormal2D()) * FMath::Min(8., Left.Size2D() * .3);
            const double Off = Goes.Size2D() + (Since < .3f ? Leads : 0.);
            if (Goes.Size2D() > (bMoving ? 6. : 3.5) && Off > Worst) { Worst = Off; Next = I; }
        }
        if (Next != INDEX_NONE)
        {
            FFoot& F = Feet[Next];
            F.From = F.At; F.SpinFrom = F.Spin;
            F.To = Want[Next] + Left * 1.05 + (bMoving ? Ahead : FVector::ZeroVector);
            F.SpinTo = WantSpin[Next];
            const double Far = FVector::Dist2D(F.From, F.To);
            F.For = float(FMath::Clamp(.17 + Far * .0016, .18, .30));
            F.High = float(FMath::Clamp(4. + Far * .16, 4., 11.));
            F.U = 0.f;
            ++Steps;
        }
    }
    double Sinks = 0.;
    for (int32 I = 0; I < 2; ++I)
    {
        FFoot& F = Feet[I];
        double Heel = 0., Up = 0.;
        if (F.U >= 0.f)
        {
            F.U += Dt / F.For;
            if (F.U >= 1.f) { F.U = -1.f; F.At = F.To; F.Spin = F.SpinTo; }
            else
            {
                const double Eases = FMath::SmoothStep(0., 1., double(F.U));
                F.At = FMath::Lerp(F.From, F.To, Eases);
                F.Spin = FQuat::Slerp(F.SpinFrom, F.SpinTo, Eases);
                Up = F.High * FMath::Sin(UE_DOUBLE_PI * F.U);
                Heel = 22. * FMath::Sin(UE_DOUBLE_PI * FMath::Min(1., F.U * 1.25)) * FMath::Clamp(FVector::Dist2D(F.From, F.To) / 35., .2, 1.);
            }
        }
        F.At.Z = Want[I].Z;
        FPalmPoseChange::FEnd& E = C.Leg[I];
        E.To = After.InverseTransformPosition(F.At + FVector(0., 0., Up));
        E.Spin = After.InverseTransformRotation(F.Spin);
        if (Heel > 0.) E.Spin = StaggerAbout(FVector::XAxisVector, -Heel) * E.Spin;
        E.Much = E.SpinMuch = Planted;
        // A leg is only so long: then he comes down.
        const FVector Joint = Space[L.At[FPalmLimbs::ThighL + I]].GetLocation() + C.Shift;
        const double Flat = FVector::Dist2D(Joint, E.To), Most = .985 * L.Leg;
        Sinks = FMath::Max(Sinks, Joint.Z - (E.To.Z + FMath::Sqrt(FMath::Max(Most * Most - Flat * Flat, 100.))));
    }
    if (Planted > 0.f) C.Shift.Z -= FMath::Clamp(Sinks, 0., 30.) * Planted;
    for (int32 I = 0; I < 2; ++I)
    {
        // The knee that was hit goes in, with the blow.
        const double Hit = I ? Knee.Now.Y : Knee.Now.X;
        if (Hit > .05) C.Leg[I].Pole = FVector((I ? 1. : -1.) * .55 * Hit, 1., 0.);
    }
    C.Apply(L, Space);

    if (Grip > .02f && Wound != INDEX_NONE)
    {
        // The hand to where it hurts: across to the shoulder, on the thigh, on the chest. Not the one with the gun.
        const int32 Side = Wound & 1, By = Wound < 2 ? 1 - Side : Wound < 4 ? Side : 0;
        const double Sign = Side ? -1. : 1.;
        const float Free = HoldsGun > .9f || (By == 1 && HoldsGun > .1f) ? 0.f : 1.f;
        // As his chest is turned now: to his left, and out of it.
        const FVector ToLeft = (Space[L.At[FPalmLimbs::UpperL]].GetLocation() - Space[L.At[FPalmLimbs::UpperL + 1]].GetLocation()).GetSafeNormal2D(1.e-4, FVector::XAxisVector), ToFront(-ToLeft.Y, ToLeft.X, 0.);
        FPalmPoseChange Reach;
        FPalmPoseChange::FEnd& Hand = Reach.Arm[By];
        FVector Points = ToLeft * (Wound < 2 ? Sign * .8 : -.7) - ToFront * .2 + FVector(0., 0., .5), Lies = -ToFront;       // the fingers, and the palm
        if (Wound < 2) { Hand.To = Space[L.At[FPalmLimbs::UpperL + Side]].GetLocation() - ToLeft * (Sign * 6.) + ToFront * 14. - FVector(0., 0., 3.); Hand.Pole = ToFront * .9 - ToLeft * (Sign * .3) - FVector::UpVector; }
        else if (Wound < 4)
        {
            Hand.To = FMath::Lerp(Space[L.At[FPalmLimbs::ThighL + Side]].GetLocation(), Space[L.At[FPalmLimbs::CalfL + Side]].GetLocation(), .3) + FVector(Sign * 8., 10., 4.);
            Hand.Pole = FVector(Sign, -.5, 0.);
            Points = Space[L.At[FPalmLimbs::CalfL + Side]].GetLocation() - Space[L.At[FPalmLimbs::ThighL + Side]].GetLocation() - FVector(Sign * 12., 0., 0.);
            Lies = FVector(-Sign * .6, -.8, 0.);
        }
        else { Hand.To = Space[L.At[FPalmLimbs::Spine5]].GetLocation() + ToLeft * 4. + ToFront * 17. - FVector(0., 0., 4.); Hand.Pole = ToLeft * .7 + ToFront * .1 - FVector::UpVector; }
        Hand.Spin = FRotationMatrix::MakeFromXZ(Points, Lies).ToQuat() * FRotationMatrix::MakeFromXZ(L.Fingers[By], L.Palm[By]).ToQuat().Inverse();
        Hand.Much = Hand.SpinMuch = Grip * .96f * Free;
        if (Free > 0.f) Reach.Apply(L, Space);
    }

    const bool bFeet = !bUp[0] && !bUp[1] && Feet[0].U < 0.f && Feet[1].U < 0.f && (FVector::Dist2D(Feet[0].At, Want[0]) < 3.6 && FVector::Dist2D(Feet[1].At, Want[1]) < 3.6);
    if ((bFeet || Planted <= 0.f) && Since > .5f && Left.SizeSquared() < .25 && Back.Size() < .6 && Over.Size() < .6 && Nod.Now.Size() < .6 && Arms.Now.X < .02 && Arms.Now.Y < .02 && Down.Now.X < .4 && Grip < .02f && Shaky < .15f)
    {
        const float Keep = Shaky;
        const int32 Did = Steps;
        *this = FPalmStaggerReel();
        Shaky = Keep; Steps = Did;
    }
}
