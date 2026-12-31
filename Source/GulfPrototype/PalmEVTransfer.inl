// The sill is 26 cm higher on the truck. Keep the outside shoe planted
// until the first one is through and on the step. Rehearsal, entry and
// exit sample the same transforms. Units are car-local centimetres.
namespace PalmEVTransfer
{
float Seconds(float Side, const FString& Model)
{
    return (Side > 0.f ? 3.08f : 2.18f) + (Model == TEXT("Cybertruck") ? .34f : 0.f);
}

// Use the reference ankle as a basis. Align the shoe toe-up towards
// the pedal rather than letting the bent shin dictate the sole angle.
void Plant(UPoseableMeshComponent* Rider, bool Left, const FVector& Pedal)
{
    constexpr auto Local=EBoneSpaces::ComponentSpace;
    const FName Foot=Left ? TEXT("foot_l") : TEXT("foot_r");
    const FName Toe=Left ? TEXT("ball_l") : TEXT("ball_r");
    const FTransform Rest=Rider->GetBoneTransformByName(Foot,Local);
    const FTransform Root=Rider->GetRelativeTransform();
    const FVector Front=Root.TransformVectorNoScale(Rider->GetBoneLocationByName(Toe,Local)-Rest.GetLocation()).GetSafeNormal();
    const FVector Aim=FVector(1.,Left ? -.085 : .055,.125).GetSafeNormal();
    const FQuat Spin=FQuat::FindBetweenNormals(Root.InverseTransformVectorNoScale(Front),Root.InverseTransformVectorNoScale(Aim));
    PlaceLimb(Rider,Left ? TEXT("thigh_l") : TEXT("thigh_r"),Left ? TEXT("calf_l") : TEXT("calf_r"),Foot,
        Pedal,FVector(1.,Left ? -.20 : (Pedal.Z > 40. ? .122 : .071),.14));
    FTransform Shoe=Rider->GetBoneTransformByName(Foot,Local);
    Shoe.SetRotation(Spin*Rest.GetRotation());
    Rider->SetBoneTransformByName(Foot,Shoe,Local);
}

void Fit(UPoseableMeshComponent* Rider, FTransform& Root, float Side, float Phase, const FTransform& Door,
    const TArray<FTransform>& Stood, const FTransform& Seat, const TArray<FTransform>& Sat, float Floor, bool bSU7 = false)
{
    if (Phase <= 0.f || Phase >= 1.f) return;
    using SolanoTransfer::FMark;
    using SolanoTransfer::Follow;
    const auto& Ref = Rider->GetSkinnedAsset()->GetRefSkeleton();
    constexpr auto Local = EBoneSpaces::ComponentSpace;
    const auto Bone = [&](FName Name, bool Sitting)
    {
        return CalimaTransfer::Held(Ref,Sitting ? Sat : Stood,Name) * (Sitting ? Seat : Door);
    };
    const auto At = [&](FName Name) { return Root.TransformPosition(Rider->GetBoneLocationByName(Name,Local)); };
    const FVector Stand = Bone(TEXT("pelvis"),false).GetLocation(), Hip = Bone(TEXT("pelvis"),true).GetLocation();
    const bool Truck = Floor > 30.f;
    const bool Cross = Side * Hip.Y < 0.;
    const auto Point = [Side](double X, double Y, double Z) { return FVector(X,Side*Y,Z); };
    // A different footing on a kerb need not lift the whole car's pose.
    const double X0 = Hip.X;
    const double Z0 = Hip.Z;
    const FMark Slide[] = {
        {.07,Stand}, {.21, Point(-40.,151.,Stand.Z-4.)},
        {.32, Point(-10.,134.,Truck ? 100. : 79.)}, {.425,Point(X0+4.,110.,Z0+14.)},
        {.52, Point(X0+4.,84.,Z0+6.)}, {.596,Point(X0+3.,59.,Z0+3.)},
        {.665, Cross ? Point(X0+1.,38.,Z0+14.) : Point(X0+2.,45.,Z0+1.)},
        {.759, Cross ? Point(X0+1.,4.,Z0+16.) : Hip},
        {.84, Cross ? Point(X0+1.,-24.,Z0+13.) : Hip}, {.938,Hip}
    };
    Root.AddToTranslation(Follow(Slide,Phase)-At(TEXT("pelvis")));
    Rider->SetRelativeTransform(Root);
    // The driver ducks laterally through the aperture. Avoid aiming the
    // forehead down the length of the bonnet and into the A pillar.
    const float Fold=Ramp(Phase,.19f,.38f)*(1.f-Ramp(Phase,.50f,.68f));
    const auto Aim = [&](FName Spine, FVector Way, double Amount)
    {
        if (Amount < .0001) return;
        const FVector Now = (At(TEXT("head"))-At(Spine)).GetSafeNormal();
        FTransform T=Rider->GetBoneTransformByName(Spine,Local);
        const FQuat Q=FQuat::FindBetweenNormals(Root.InverseTransformVectorNoScale(Now),
            Root.InverseTransformVectorNoScale(Way.GetSafeNormal()));
        T.SetRotation(FQuat::Slerp(FQuat::Identity,Q,Amount)*T.GetRotation());
        Rider->SetBoneTransformByName(Spine,T,Local);
    };
    const FVector Bow=Point(.14,-.74,.433);
    Aim(TEXT("spine_01"),Bow,.57*Fold);
    Aim(TEXT("spine_03"),Bow,Fold);
    if (Cross)
    {
        const double T=Ramp(Phase,.535f,.66f)*(1.f-Ramp(Phase,.829f,.944f));
        Aim(TEXT("spine_01"),FMath::Lerp(FVector(.12,-.69,.55),FVector(Truck ? -.161 : -.235,Truck ? -.34 : -.281,Truck ? .448 : .493),double(Ramp(Phase,.697f,.82f))),T);
    }
    // Fold at the waist while crossing the bolsters, then settle back
    // once the knees are through. Do not displace either foot or the hips.
    if (Cross)
    {
        const double Settle=Ramp(Phase,.837f,.881f)*(1.f-Ramp(Phase,.9f,.976f));
        const FVector Straight=(At(TEXT("head"))-At(TEXT("spine_01"))).GetSafeNormal();
        Aim(TEXT("spine_01"),Straight+FVector(0.062,.025,0.),Settle);
        if (bSU7)
        {
            // Clear the sloping rail just before the head passes the driver bolster.
            const double Tuck=Ramp(Phase,.835f,.866f)*(1.f-Ramp(Phase,.89f,.928f));
            const FVector UpNow=(At(TEXT("head"))-At(TEXT("spine_01"))).GetSafeNormal();
            Aim(TEXT("spine_01"),UpNow+FVector(-.014,.027,0.),Tuck);
        }
    }
    for (int32 I=0; I<2; ++I)
    {
        const bool Left = I==0, Lead = Left == (Side>0.f);
        const FName Thigh=Left ? TEXT("thigh_l") : TEXT("thigh_r");
        const FName Knee=Left ? TEXT("calf_l") : TEXT("calf_r");
        const FName Heel=Left ? TEXT("foot_l") : TEXT("foot_r");
        const FTransform A=Bone(Heel,false), B=Bone(Heel,true);
        const FVector Begin=A.GetLocation(), Rest=B.GetLocation();
        const FMark Inside[] = {
            {.103,Begin}, {.21,Point(-27.,128.,Floor+20.)}, {.32,Point(20.,101.,Floor+26.)},
            {.428,Point(X0+40.,65.,Floor+21.)}, {.525,Point(X0+52.,42.,Floor+15.)},
            {.61,Cross ? Point(X0+42.,34.,Z0+1.) : Point(X0+59.,34.,Floor+13.1)},
            {.673,Cross ? Point(X0+8.,18.,Z0+17.) : Rest},
            {.741,Cross ? Point(X0+11.,-18.,Z0+18.) : Rest},
            {.81,Cross ? Point(X0+46.,-49.,Floor+19.9) : Rest}, {.911,Rest}
        };
        // The outer shoe must not dip to road height while its heel
        // is still over a raised pavement. Door carries the actual stance.
        const double ClearStep=Truck ? 33. : Cross ? FMath::Max(22.,Begin.Z+0.62) : 22.;
        const FMark Outside[] = {
            {Truck ? .29 : .238,Begin}, {.37,Point(-19.,145.,ClearStep)},
            {.48,Point(5.,125.,Floor+20.)}, {.569,Point(X0+34.,96.,Floor+24.)},
            {.658,Point(X0+42.,64.,Floor+18.)},
            {.714,Cross ? Point(X0+40.,42.,Z0+2.) : Point(X0+56.,54.,Floor+14.)},
            {.781,Cross ? Point(X0+7.,17.,Z0+17.) : Rest},
            {.848,Cross ? Point(X0+10.,-16.,Z0+17.) : Rest},
            // Take the trailing calf around the pickup's taller console.
            {.906,Cross ? Point(X0+58.,Truck ? -30.98 : -30.3,Floor+(Truck ? 16.4 : 17.36)) : Rest},
            {.934,Cross && !Truck ? Rest+FVector(0.,0.,1.43) : Rest}, {.966,Rest}
        };
        const FName Shoulder=Left ? TEXT("upperarm_l") : TEXT("upperarm_r");
        const FName Elbow=Left ? TEXT("lowerarm_l") : TEXT("lowerarm_r");
        const FName Palm=Left ? TEXT("hand_l") : TEXT("hand_r");
        // Approach from behind the rim and close the last gap on contact.
        const double Unheld=1.-Ramp(Phase,Cross ? .89f : .835f,Cross ? .952f : .954f);
        const FVector Wheel=Bone(Palm,true).GetLocation()-FVector(3.3*(Cross ? .25 : 1.)*Unheld,0.,0.);
        const FMark Brace[] = {
            {0., Point(-47.,142.,107.)}, {.18,Point(-32.,Truck ? 136. : 130.,108.)},
            {.315,Point(9.,Truck ? 98.5 : 96.,Z0+47.)}, {.452,Point(X0+26.,58.,Z0+35.)},
            {.58,Point(X0+21.,22.,Z0+35.)}, {.68,Cross ? Point(X0+17.,7.,Z0+39.) : Wheel},
            {.825,Cross ? Point(X0+23.,Truck ? -49.1 : -53.,Z0+37.) : Wheel}, {.931,Wheel}
        };
        const FMark Pull[] = {
            {0., Point(-48.,Truck ? 155. : 146.,105.)}, {.163,Point(-35.,166.,99.)},
            {.32,Point(19.,146.,Z0+54.)}, {.455,Point(34.,120.,Z0+42.)},
            {.555,Point(X0+28.,109.,Z0+36.)}, {.658,Point(X0+24.,84.,Z0+34.)},
            {.76,Cross ? Point(X0+23.,47.,Z0+37.) : Point(X0+34.,65.,Z0+33.)},
            {.857,Cross ? Point(X0+24.,14.,Z0+39.) : Wheel}, {.956,Wheel}
        };
        const float Touch=Ramp(Phase,.0f,Lead ? .085f : .057f)*(1.f-Ramp(Phase,.927f,.99f));
        // Sweep the fingers behind the lower rim on the way from the
        // door. When crossing the console both wrists approach later,
        // as the shoulders square up. Leave the seated grip unchanged.
        FVector Reach=Lead ? Follow(Brace,Phase) : Follow(Pull,Phase);
        if (Cross)
            Reach.X-=1.59*Ramp(Phase,.89f,.94f)*(1.f-Ramp(Phase,.956f,.989f));
        else if (Left)
            Reach.X-=(bSU7 ? 2.34 : 1.32)*Ramp(Phase,.71f,.756f)*(1.f-Ramp(Phase,.801f,.861f));
        PlaceLimb(Rider,Shoulder,Elbow,Palm,Reach,
            Point(-.72,Lead ? -.58 + (Truck && Cross ? .163*Ramp(Phase,.767f,.851f)*(1.f-Ramp(Phase,.889f,.946f)) : 0.) : .7,-.46),Touch);
        const float Weight=Ramp(Phase,.008f,.101f)*(1.f-Ramp(Phase,.92f,.992f));
        if (Weight < .001f) continue;
        const float In=Lead ? Ramp(Phase,.13f,.484f) : Ramp(Phase,.285f,.673f);
        const float Over=Cross ? (Lead ? Ramp(Phase,.558f,.659f)*(1.f-Ramp(Phase,.737f,.835f)) :
            Ramp(Phase,.681f,.752f)*(1.f-Ramp(Phase,.849f,.918f))) : 0.f;
        const FVector BasePole(1.-.69*In,(Left ? -1. : 1.)*(.59-.25*In),.17+.85*In);
        FVector Pole=FMath::Lerp(BasePole,FVector(.69,Left ? -.43 : .24,1.36),double(Over));
        if (Left)
        {
            const float Fan=Cross ? Ramp(Phase,.745f,.803f)*(1.f-Ramp(Phase,.838f,.916f)) :
                Ramp(Phase,.64f,.72f)*(1.f-Ramp(Phase,.76f,.84f));
            Pole.Y-=Fan*.76;
            if (Truck && Cross) Pole.Y-=.08*Ramp(Phase,.844f,.9f)*(1.f-Ramp(Phase,.915f,.962f));
        }
        else
        {
            Pole.Y-=.17*Ramp(Phase,.78f,.91f);
            if (Cross) Pole.Y+=(Truck ? .345 : .157)*Ramp(Phase,.84f,.884f)*(1.f-Ramp(Phase,.9f,.94f));
        }
        const FQuat Prior=Rider->GetBoneTransformByName(Heel,Local).GetRotation();
        PlaceLimb(Rider,Thigh,Knee,Heel,Lead ? Follow(Inside,Phase) : Follow(Outside,Phase),Pole,Weight);
        FTransform Shoe=Rider->GetBoneTransformByName(Heel,Local);
        const FQuat Turn=FQuat::Slerp(A.GetRotation(),B.GetRotation(),In);
        const FVector Toe=(Bone(Left ? TEXT("ball_l") : TEXT("ball_r"),true).GetLocation()-Rest).GetSafeNormal();
        const FVector Flat=FVector(Toe.X,Toe.Y,.075).GetSafeNormal();
        const FQuat Level=FQuat::Slerp(FQuat::Identity,FQuat::FindBetweenNormals(Toe,Flat),In*(1.f-Ramp(Phase,.74f,.942f)));
        Shoe.SetRotation(FQuat::Slerp(Prior,Root.GetRotation().Inverse()*(Level*Turn),Weight));
        Rider->SetBoneTransformByName(Heel,Shoe,Local);
    }
}
}
