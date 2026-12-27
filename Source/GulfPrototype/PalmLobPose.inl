// Only values are copied into the animation worker. It never samples a
// controller, camera or projectile and cannot create a second release.
struct FPalmLobPose
{
    double Age=-1.;
    double Pitch=0.;
    double Yaw=0.;

    void Take(const AGulfCharacter* Hero)
    {
        Age=-1.;
        if (!Hero || !Hero->IsPlayerControlled() || !Hero->IsGrenadeInHand() || Hero->IsDead() ||
            Hero->IsSwimmingNow() || Hero->IsFirstPerson() || !Hero->GetWorld()) return;
        Age=Hero->TossAge(Hero->GetWorld()->GetTimeSeconds());
        if (Age<0.) return;
        const FRotator Relative=(Hero->GetControlRotation()-Hero->GetActorRotation()).GetNormalized();
        Pitch=FMath::Clamp(Relative.Pitch,-32.,34.);
        Yaw=FMath::Clamp(Relative.Yaw,-30.,30.);
    }

    void Evaluate(FPoseContext& Output) const
    {
        using F=FPalmLobClock;
        if (Age<0. || Age>=F::Catch) return;
        const double Cock=FMath::SmoothStep(0.,F::Wind,Age);
        const double Snap=FMath::SmoothStep(F::Wind,F::LetGo,Age);
        const double Pass=FMath::SmoothStep(F::LetGo,F::Follow,Age);
        const double Fade=1.-FMath::SmoothStep(F::Follow,F::Catch,Age);
        const double Blend=Cock*Fade;
        if (Blend<.001) return;

        const FBoneContainer& Rig=Output.Pose.GetBoneContainer();
        auto Find=[&](const TCHAR* Label)
        {
            const int32 N=Rig.GetPoseBoneIndexForBoneName(FName(Label));
            return N==INDEX_NONE?FCompactPoseBoneIndex(INDEX_NONE):Rig.MakeCompactPoseIndex(FMeshPoseBoneIndex(N));
        };
        const auto Spine=Find(TEXT("spine_03"));
        if (Spine.IsValid())
        {
            const auto Parent=Rig.GetParentBoneIndex(Spine);
            if (Parent.IsValid())
            {
                FCSPose<FCompactPose> Before;
                Before.InitPose(Output.Pose);
                const FTransform Base=Before.GetComponentSpaceTransform(Parent);
                const FVector Axis=Base.InverseTransformVectorNoScale(FVector::ZAxisVector);
                const double Twist=(13.-27.*Snap-4.5*Pass)*Blend;
                auto& Local=Output.Pose[Spine];
                Local.SetRotation((FQuat(Axis,FMath::DegreesToRadians(Twist))*Local.GetRotation()).GetNormalized());
            }
        }
        // Rotation-only blending keeps authored limb lengths, planted feet,
        // turns and the crouch height of the underlying movement intact.
        FCSPose<FCompactPose> Space;
        Space.InitPose(Output.Pose);
        auto Arm=[&](bool bRight,FVector At,FVector Pole,double Weight)
        {
            const auto Top=Find(bRight?TEXT("upperarm_r"):TEXT("upperarm_l"));
            const auto Mid=Find(bRight?TEXT("lowerarm_r"):TEXT("lowerarm_l"));
            const auto Wrist=Find(bRight?TEXT("hand_r"):TEXT("hand_l"));
            if (!Top.IsValid() || !Mid.IsValid() || !Wrist.IsValid()) return;
            const auto Shoulder=Rig.GetParentBoneIndex(Top);
            if (!Shoulder.IsValid() || Rig.GetParentBoneIndex(Mid)!=Top || Rig.GetParentBoneIndex(Wrist)!=Mid)
                return;
            const FTransform Base=Space.GetComponentSpaceTransform(Shoulder);
            FTransform A=Space.GetComponentSpaceTransform(Top),B=Space.GetComponentSpaceTransform(Mid);
            FTransform Hand=Space.GetComponentSpaceTransform(Wrist);
            const double Reach=FVector::Distance(A.GetLocation(),B.GetLocation())+
                FVector::Distance(B.GetLocation(),Hand.GetLocation());
            if (Reach<5.) return;
            const FQuat InMesh=FRotator(0.,90.,0.).Quaternion();
            At=InMesh.RotateVector(At.GetClampedToMaxSize(Reach*.977));
            Pole=InMesh.RotateVector(Pole).GetSafeNormal()*520.;
            const FVector Origin=A.GetLocation();
            AnimationCore::SolveTwoBoneIK(A,B,Hand,Origin+Pole,Origin+At,false,1.,1.);
            auto Set=[&](FCompactPoseBoneIndex Bone,const FQuat& Turn)
            {
                auto& Existing=Output.Pose[Bone];
                Existing.SetRotation(FQuat::Slerp(Existing.GetRotation(),Turn,Weight).GetNormalized());
            };
            Set(Top,A.GetRelativeTransform(Base).GetRotation());
            Set(Mid,B.GetRelativeTransform(A).GetRotation());
        };

        // A raised elbow leads the curve. The hand passes above the
        // shoulder, extends along the view line and crosses to the left.
        const FVector Direction=FRotator(Pitch,Yaw,0.).Vector();
        const FVector Release=Direction*59.+FVector(0.,-9.,4.);
        FVector Right=FMath::Lerp(FVector(-18.,15.,25.),Release,Snap);
        Right.Z+=22.*FMath::Sin(UE_DOUBLE_PI*Snap);
        Right=FMath::Lerp(Right,FVector(33.,-24.,-23.),Pass);
        Arm(true,Right,FMath::Lerp(FVector(-.72,1.,.02),FVector(-.19,.91,-.72),Snap),Blend);
        const FVector Brace=FMath::Lerp(FVector(39.,-3.,-1.),FVector(6.,-11.,-39.),Snap);
        Arm(false,Brace,FVector(-.45,-.69,-.78),Blend*.82);
    }
};
