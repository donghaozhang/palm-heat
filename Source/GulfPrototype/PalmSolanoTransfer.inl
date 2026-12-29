// Low two-seat body. The roof is barely a metre above the sill. First turn
// the pelvis and sit on the edge, then bring the trailing heel through. The
// second slide only applies when the driver comes through the passenger door.
// The same poses are followed in reverse, including the collision rehearsal.
namespace SolanoTransfer
{
struct FMark
{
    double T;
    FVector At;
};

template<int N>
FVector Follow(const FMark (&Path)[N], double T)
{
    for (int32 I=1; I<N; ++I)
    {
        if (T > Path[I].T) continue;
        const auto& A = Path[I-1];
        const auto& B = Path[I];
        const double H = B.T - A.T, U = FMath::Clamp((T-A.T)/H,0.,1.);
        const FVector In = I > 1 ? (B.At-Path[I-2].At)*(H/(B.T-Path[I-2].T)) : FVector::ZeroVector;
        const FVector Out = I+1 < N ? (Path[I+1].At-A.At)*(H/(Path[I+1].T-A.T)) : FVector::ZeroVector;
        return FMath::Lerp(A.At,B.At,U*U*(3.-2.*U)) + (In*(1.-U)-Out*U)*(U*(1.-U));
    }
    return Path[N-1].At;
}

void Fit(UPoseableMeshComponent* Rider, FTransform& Root, float Side, float Phase,
    const FTransform& Door, const TArray<FTransform>& Stood, const FTransform& Seat, const TArray<FTransform>& Sat)
{
    if (Phase <= 0.f || Phase >= 1.f) return;
    const auto& Ref = Rider->GetSkinnedAsset()->GetRefSkeleton();
    constexpr auto LocalSpace = EBoneSpaces::ComponentSpace;
    const auto Mark = [&](FName Name, bool bSeat)
    {
        return CalimaTransfer::Held(Ref, bSeat ? Sat : Stood, Name) * (bSeat ? Seat : Door);
    };
    const auto Point = [&](FName Name) { return Root.TransformPosition(Rider->GetBoneLocationByName(Name, LocalSpace)); };
    const FVector HipA=Mark(TEXT("pelvis"),false).GetLocation(), HipB=Mark(TEXT("pelvis"),true).GetLocation();
    const bool Cross = Side * HipB.Y < 0.;
    const auto Here = [Side](double X, double Y, double Z) { return FVector(X,Side*Y,Z); };
    // From the passenger side, carry the pelvis above the centre tunnel
    // until both knees clear it. Lower onto the bolsters after crossing.
    const FMark Hips[] = {
        {.10, HipA}, {.26, Here(-34.,146.,94.)}, {.40, Here(-16.,120.,56.)},
        {.51, Here(-8.,90.,42.)}, {.63, Here(-8.,55.,35.)},
        {.72, Cross ? Here(-10.,30.,45.) : Here(-9.,37.,28.)},
        {.785, Cross ? Here(-10.,0.,45.) : HipB}, {.842, Cross ? Here(-10.,-23.,43.5) : HipB},
        {.89, Cross ? Here(-9.,-34.,31.) : HipB}, {.94,HipB}
    };
    Root.AddToTranslation(Follow(Hips, Phase) - Point(TEXT("pelvis")));
    Rider->SetRelativeTransform(Root);
    // Keep the neck below the upper door seal before straightening.
    const float Fold = Ramp(Phase,.22f,.43f)*(1.f-Ramp(Phase,.54f,.715f));
    if (Fold > .001f)
    {
        // Bow through the aperture, with the head to the side of the
        // windscreen pillar instead of pitching straight into the glass.
        const auto Aim = [&](FName Spine, double Share)
        {
            const FVector Now = (Point(TEXT("head"))-Point(Spine)).GetSafeNormal();
            const FVector Way = Here(.30, -.72, .34).GetSafeNormal();
            FTransform T = Rider->GetBoneTransformByName(Spine,LocalSpace);
            const FQuat Swing = FQuat::FindBetweenNormals(Root.InverseTransformVectorNoScale(Now),Root.InverseTransformVectorNoScale(Way));
            T.SetRotation(FQuat::Slerp(FQuat::Identity,Swing,Fold*Share)*T.GetRotation());
            Rider->SetBoneTransformByName(Spine,T,LocalSpace);
        };
        Aim(TEXT("spine_01"),.52);
        Aim(TEXT("spine_03"),1.);
    }

    if (Cross)
    {
        // Stay under the roof while taking weight off the seat to clear the console.
        const double Low = Ramp(Phase,.581f,.76f)*(1.f-Ramp(Phase,.834f,.967f));
        FTransform T = Rider->GetBoneTransformByName(TEXT("spine_01"),LocalSpace);
        const FVector Axis = Root.InverseTransformVectorNoScale(FVector(-.2,1.,0.)).GetSafeNormal();
        T.SetRotation(FQuat(Axis,FMath::DegreesToRadians(43.*Low))*T.GetRotation());
        Rider->SetBoneTransformByName(TEXT("spine_01"),T,LocalSpace);
    }

    for (int32 I=0; I<2; ++I)
    {
        const bool Left = I==0, Lead = Left == (Side > 0.f);
        const FName Thigh = Left ? TEXT("thigh_l") : TEXT("thigh_r");
        const FName Calf = Left ? TEXT("calf_l") : TEXT("calf_r");
        const FName Heel = Left ? TEXT("foot_l") : TEXT("foot_r");
        const FTransform Start = Mark(Heel,false), End = Mark(Heel,true);
        const FVector A=Start.GetLocation(), B=End.GetLocation();
        const FMark First[] = {
            {.13,A}, {.26,Here(-15.,125.,44.)}, {.38,Here(13.,91.,46.)}, {.48,Here(22.,65.,36.)},
            {.61, Cross ? Here(35.,37.,28.5) : Here(28.6,38.,29.4)},
            {.70, Cross ? Here(52.,19.,33.1) : Here(50.3,24.3,28.)},
            {Cross ? .734 : .75, Cross ? Here(46.6,-9.7,33.1) : Here(59.,30.,27.5)},
            {.822, Cross ? Here(32.9,-46.,28.) : B}, {.915,B}
        };
        const FMark Last[] = {
            {.26, A}, {.39,Here(-10.,149.,33.)}, {.49,Here(11.,131.,39.)},
            {.59,Here(20.,99.,46.)}, {.69,Here(25.,71.,41.)},
            {.748,Cross ? Here(37.,36.,30.5) : Here(43.,58.,29.5)},
            {.81, Cross ? Here(52.,14.,32.) : B}, {.857, Cross ? Here(55.,-12.,32.) : B},
            {.913, Cross ? Here(57.,-28.,27.) : B}, {.96,B}
        };
        const FName Shoulder = Left ? TEXT("upperarm_l") : TEXT("upperarm_r");
        const FName Elbow = Left ? TEXT("lowerarm_l") : TEXT("lowerarm_r");
        const FName Palm = Left ? TEXT("hand_l") : TEXT("hand_r");
        const FVector OnWheel = Mark(Palm,true).GetLocation();
        const FMark Outside[] = {
            // Let the trailing edge pass behind the knuckles before the
            // palm comes forward to the armrest. Keep the elbow outside
            // the raised thigh until the shoulder is in the aperture.
            {0.,Here(-42.,166.,99.)}, {.10,Here(-40.,166.,93.)},
            {.21,Here(-19.,161.,96.)}, {.30,Here(7.,140.,91.)},
            {.393,Here(33.,125.,73.)}, {.48,Here(37.,118.,67.)},
            {.57,Here(33.,105.,66.)}, {.65,Here(25.,94.,65.)},
            {.73,Cross ? Here(22.,68.,68.) : Here(24.,86.,62.)},
            {.85,Cross ? Here(23.,29.,62.) : Here(24.,69.,63.)}, {.97,OnWheel}
        };
        const FMark Inside[] = {
            {0.,Here(-51.,143.,81.)}, {.16,Here(-42.,125.,78.)},
            {.30,Here(-9.,99.,72.)}, {.46,Here(20.,62.,65.)},
            {.62,Here(9.,23.,63.)}, {.74,Cross ? Here(18.,3.,65.) : OnWheel},
            {.85,Cross ? Here(17.,-51.,61.) : OnWheel}, {.95,OnWheel}
        };
        const float Touch = Ramp(Phase,.0f,Lead ? .081f : .043f)*(1.f-Ramp(Phase,.91f,.99f));
        const FVector PalmGoal = Lead ? Follow(Inside,Phase) : Follow(Outside,Phase);
        PlaceLimb(Rider,Shoulder,Elbow,Palm,PalmGoal,Here(-.7,Lead ? -.61 : .88,-.43),Touch);

        const float Open = Ramp(Phase, .02f, .14f);
        const float Hold = Open * (1.f - Ramp(Phase, .875f, .98f));
        if (Hold <= .001f) continue;
        const float In = Lead ? Ramp(Phase,.15f,.51f) : Ramp(Phase,.29f,.66f);
        FVector To = Lead ? Follow(First,Phase) : Follow(Last,Phase);
        To.Z += (Cross ? 1. : 1.35) * Ramp(Phase,.58f,.64f)*(1.f-Ramp(Phase,.82f,.92f));

        const float Fan = Lead ? Ramp(Phase,.48f,.61f)*(1.f-Ramp(Phase,.825f,.93f)) : 0.f;
        // When crossing the console the lead ankle first tucks back,
        // letting the shin pass below the wheel. Extend towards the pedals
        // only after the knee has passed the lower rim.
        const double Reach = Cross ? .16 : -.88;
        const double Swing = Cross ? 1.13 : .06;
        const double Tuck = Cross ? .70 * Ramp(Phase,.71f,.766f) * (1.f-Ramp(Phase,.805f,.86f)) : 0.;
        const FVector Pole(1. - .92*In + Reach*Fan,
            (Left ? -1. : 1.) * (.58 + Swing*Fan), .25 + .75*In - Tuck*Fan);
        const FQuat Prior = Rider->GetBoneTransformByName(Heel,LocalSpace).GetRotation();
        PlaceLimb(Rider,Thigh,Calf,Heel,To,Pole,Hold);
        FTransform Ankle = Rider->GetBoneTransformByName(Heel,LocalSpace);
        const FName Ball = Left ? TEXT("ball_l") : TEXT("ball_r");
        const FQuat HeelTurn = FQuat::Slerp(Start.GetRotation(),End.GetRotation(),In);
        const FVector Tip = (Mark(Ball,true).GetLocation() - B).GetSafeNormal();
        const FVector Flat = FVector(Tip.X,Tip.Y,.12).GetSafeNormal();
        const float AnkleWeight = (Lead ? Ramp(Phase,.32f,.47f) : Ramp(Phase,.57f,.69f)) *
            (1.f-Ramp(Phase,Cross ? .865f : .73f,.948f));
        const FQuat Clear = FQuat::Slerp(FQuat::Identity,FQuat::FindBetweenNormals(Tip,Flat),AnkleWeight);
        Ankle.SetRotation(FQuat::Slerp(Prior,Root.GetRotation().Inverse() * (Clear * HeelTurn),Hold));
        Rider->SetBoneTransformByName(Heel,Ankle,LocalSpace);
    }
}
}
