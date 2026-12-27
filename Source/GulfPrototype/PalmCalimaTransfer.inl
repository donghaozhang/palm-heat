// Centimetres in the coupe's model space. Positive lateral coordinates
// are distances toward the open side. Both exits run the same paths in
// reverse. The unmodified standing and driving poses own the endpoints.
namespace CalimaTransfer
{
struct FKey
{
    double Time;
    FVector P;
};

// A cubic with tangents measured in normalized seat time.
// Stop each axis at a reversal, so a planted foot cannot overshoot the
// pavement when the other foot starts climbing over the sill.
template <int N>
FVector Path(const FKey (&Keys)[N], double T, double Side)
{
    int I=1;
    while (I<N-1 && T>Keys[I].Time) ++I;
    const FKey& A=Keys[I-1];
    const FKey& B=Keys[I];
    const FKey& Prev=Keys[FMath::Max(0,I-2)];
    const FKey& Next=Keys[FMath::Min(N-1,I+1)];
    const double Step=B.Time-A.Time;
    const double U=FMath::Clamp((T-A.Time)/Step,0.,1.);
    const FVector Span=B.P-A.P;
    FVector Start=(B.P-Prev.P)*(Step/(B.Time-Prev.Time));
    FVector End=(Next.P-A.P)*(Step/(Next.Time-A.Time));
    for (int K=0; K<3; ++K)
    {
        if ((A.P[K]-Prev.P[K])*Span[K]<=0.) Start[K]=0.;
        if ((Next.P[K]-B.P[K])*Span[K]<=0.) End[K]=0.;
    }
    FVector Now=A.P+Span*(U*U*(3.-2.*U))+U*(1.-U)*((1.-U)*Start-U*End);
    Now.Y*=Side;
    return Now;
}

static const FKey Hips[]{
    {0.,{-39.,172.,99.}}, {0.14,{-38.,169.,91.}}, {0.27,{-32.,157.,77.}},
    {0.38,{-23.,134.,60.}}, {0.49,{-11.,101.,51.}}, {0.56,{0.,78.,49.}},
    {0.67,{30.5,43.,43.5}}, {0.73,{37.5,25.,40.3}}, {0.795,{39.,8.,40.}},
    {0.88,{40.2,0.,39.6}}};
static const FKey Spine[]{
    {0.,{3.,-2.,56.}}, {0.16,{5.,-9.,56.}}, {0.25,{0.,-11.,57.}},
    {0.355,{-15.,-9.,56.}}, {0.45,{-29.,-3.,50.}}, {0.54,{-33.,1.,48.}},
    {0.6,{-32.,0.,48.}}, {0.7,{-24.,0.,50.}}, {0.79,{-23.,0.,54.}},
    {0.88,{-21.,0.,56.}}};
static const FKey Lead[]{
    {0.,{-52.,172.,10.}}, {0.11,{-52.,172.,10.}}, {0.21,{-45.,147.,20.}},
    {0.315,{-23.,112.,39.}}, {0.415,{3.,80.,45.}}, {0.505,{24.,52.,41.}},
    {0.61,{52.,26.,40.}}, {0.69,{85.,0.,36.}}, {0.78,{106.,-7.,23.}},
    {0.88,{111.,-9.,21.6}}};
static const FKey Trail[]{
    {0.,{-29.,180.,10.}}, {0.24,{-29.,180.,10.}}, {0.37,{-16.,175.,10.}},
    {0.47,{3.,157.,11.}}, {0.55,{14.,128.,19.}}, {0.625,{21.,97.,40.}},
    {0.69,{51.,67.,39.}}, {0.74,{76.,48.,39.}}, {0.806,{100.,17.,29.}},
    {0.88,{111.,9.,21.6}}};
static const FKey Brace[]{
    {0.,{-26.,177.,98.}}, {0.22,{-27.,173.,83.}}, {0.34,{-24.,157.,68.}},
    {0.45,{-23.,132.,59.}}, {0.54,{-15.,116.,53.}}, {0.61,{-10.,93.,51.}},
    {0.7,{26.,66.,54.}}, {0.795,{57.,34.,61.}}, {0.88,{70.,19.5,71.}}};
static const FKey Inner[]{
    {0.,{-55.,164.,98.}}, {0.22,{-53.,145.,83.}}, {0.34,{-40.,111.,74.}},
    {0.43,{-22.,83.,68.}}, {0.545,{19.,51.,64.}}, {0.64,{47.,30.,63.}},
    {0.77,{63.,2.,67.}}, {0.88,{70.,-19.5,71.}}};

void Pose(UPoseableMeshComponent* Rider, FTransform& Root, float Side, float Phase)
{
    const float Weight=Ramp(Phase,0.f,.16f)*(1.f-Ramp(Phase,.82f,.94f));
    if (Weight<=.0001f) return;
    constexpr auto Space=EBoneSpaces::ComponentSpace;
    auto Bone=[&](FName Name) { return Rider->GetBoneTransformByName(Name,EBoneSpaces::ComponentSpace); };
    auto Point=[&](FName Name) { return Root.TransformPosition(Bone(Name).GetLocation()); };
    const bool Left=Side<0.f;
    for (const TCHAR* Joint : {TEXT("pelvis"),TEXT("spine_01"),TEXT("head"),
                              TEXT("foot_l"),TEXT("foot_r"),TEXT("ball_l"),TEXT("ball_r")})
    {
        if (Rider->GetBoneIndex(Joint)==INDEX_NONE) return;
    }

    // Rotate to the road before dropping below the roof rail. Translate
    // the whole rig, never the bones of the arms or legs individually.
    Root.AddToTranslation((Path(Hips,Phase,Side)-Point(TEXT("pelvis")))*Weight);
    Rider->SetRelativeTransform(Root);
    FTransform Lumbar=Bone(TEXT("spine_01"));
    const FVector Neck=Point(TEXT("head"))-Root.TransformPosition(Lumbar.GetLocation());
    const FVector Aim=FMath::Lerp(Neck,Path(Spine,Phase,Side),Weight);
    const FQuat Bow=FQuat::FindBetweenNormals(
        Root.InverseTransformVectorNoScale(Neck).GetSafeNormal(),
        Root.InverseTransformVectorNoScale(Aim).GetSafeNormal());
    Lumbar.SetRotation((Bow*Lumbar.GetRotation()).GetNormalized());
    Rider->SetBoneTransformByName(TEXT("spine_01"),Lumbar,Space);

    // Fold and turn the leading leg while the near shoe bears weight.
    // Keep the near knee below the raised latch, then turn it toward
    // the steering column only after the heel is over the sill.
    for (int Leg=0; Leg<2; ++Leg)
    {
        const bool Outside=(Leg==0)==Left;
        const FName Heel=Leg ? TEXT("foot_r") : TEXT("foot_l");
        const FName Toe=Leg ? TEXT("ball_r") : TEXT("ball_l");
        const FQuat Initial=Bone(Heel).GetRotation();
        const FVector Front=(Bone(Toe).GetLocation()-Bone(Heel).GetLocation()).GetSafeNormal();
        const double Pass=Outside ? Ramp(Phase,.52f,.613f)*(1.f-Ramp(Phase,.65f,.735f)) : 0.;
        const FVector Pole(1.,Side*((Outside ? .34 : -.34)-.33*Pass),.42+.36*Pass);
        const FVector Target=Outside ? Path(Trail,Phase,Side) : Path(Lead,Phase,Side);
        PlaceLimb(Rider,Leg?TEXT("thigh_r"):TEXT("thigh_l"),Leg?TEXT("calf_r"):TEXT("calf_l"),Heel,
            Target,Pole,Weight);

        const double Slope=Outside ? FMath::Lerp(-.44,.10,double(Ramp(Phase,.45f,.665f))) :
            FMath::Lerp(-.44,.29,double(Ramp(Phase,.21f,.55f)));
        const double Angle=-.98*(1.-Ramp(Phase,.09f,.44f));
        const FVector FootGoal(FMath::Cos(Angle),Side*FMath::Sin(Angle),Slope);
        const FVector InRig=Root.InverseTransformVectorNoScale(FootGoal).GetSafeNormal();
        FTransform Foot=Bone(Heel);
        const FQuat Flat=FQuat::FindBetweenNormals(Front,InRig)*Initial;
        Foot.SetRotation(FQuat::Slerp(Initial,Flat,Weight).GetNormalized());
        Rider->SetBoneTransformByName(Heel,Foot,Space);
    }

    // Keep the outside elbow behind the moving door. The inside arm
    // passes over the first thigh, not straight through the raised knee.
    for (int Arm=0; Arm<2; ++Arm)
    {
        const bool Outside=(Arm==0)==Left;
        const FVector Wrist=Outside ? Path(Brace,Phase,Side) : Path(Inner,Phase,Side);
        PlaceLimb(Rider,Arm?TEXT("upperarm_r"):TEXT("upperarm_l"),Arm?TEXT("lowerarm_r"):TEXT("lowerarm_l"),
            Arm?TEXT("hand_r"):TEXT("hand_l"),Wrist,FVector(-1.,Side*(Outside ? .46 : -.45),-.65),Weight);
    }
}
}
