// Additional palms for open lawns. See Tools/Interiors/trees.json and the
// TreeGen notice shipped with these six locally generated meshes.
namespace TideShop
{
struct FStreetGrove
{
    enum ETree : int32 { Silver, Coconut, Fan, Count };
    struct FPair
    {
        TFuture<TSharedPtr<PalmFurniture::FKit>> Bark, Leaves;
        UStaticMesh* Stem = nullptr;
        UStaticMesh* Crown = nullptr;
    } Species[Count];
    struct FCut { double Z, X, Y, R; };
    // Horizontal slices of each generated trunk in cm, before half-scale storage.
    static constexpr FCut CoralFan[] = {
        {1.00, -1.88, -1.19, 62.27},
        {29.17, -1.71, -2.14, 50.48},
        {57.33, -1.47, -2.86, 44.96},
        {85.50, -1.06, -3.32, 42.21},
        {113.67, -0.22, -3.53, 40.52},
        {141.83, 0.44, -3.77, 39.35},
        {170.00, 1.33, -3.41, 38.63},
        {198.17, 1.64, -2.54, 37.98},
        {226.33, 2.14, -1.41, 37.32},
        {254.50, 2.23, -0.19, 36.69},
        {282.67, 2.18, 0.74, 36.19},
        {310.83, 1.56, 1.17, 35.75},
        {339.00, 0.75, 1.65, 35.05}
    };
    static constexpr FCut KeysCoco[] = {
        {1.00, -1.66, -1.22, 37.12},
        {69.08, -0.39, -18.12, 28.94},
        {137.17, 2.77, -33.79, 25.35},
        {205.25, 7.88, -46.51, 23.22},
        {273.33, 12.40, -54.14, 22.02},
        {341.42, 16.00, -56.39, 21.24},
        {409.50, 16.28, -55.54, 20.72},
        {477.58, 12.59, -54.37, 20.11},
        {545.67, 5.17, -55.91, 19.76},
        {613.75, -5.49, -62.77, 19.58},
        {681.83, -16.08, -77.54, 19.50},
        {749.92, -25.46, -99.26, 19.57},
        {818.00, -30.25, -125.40, 19.86}
    };
    static constexpr FCut PierFan[] = {
        {1.00, -2.64, -1.59, 72.50},
        {74.25, -2.83, -1.73, 54.27},
        {147.50, -3.21, -3.08, 47.77},
        {220.75, -2.97, -5.12, 44.56},
        {294.00, -2.39, -7.82, 42.77},
        {367.25, -0.61, -10.55, 41.96},
        {440.50, 1.66, -12.62, 41.10},
        {513.75, 4.42, -13.00, 40.27},
        {587.00, 7.14, -11.62, 39.52},
        {660.25, 8.48, -8.63, 38.60},
        {733.50, 9.86, -4.09, 37.92},
        {806.75, 9.71, 1.20, 37.31},
        {880.00, 7.90, 6.09, 36.79}
    };
    bool bEnabled = false;
    void Begin()
    {
        bEnabled = !FParse::Param(FCommandLine::Get(), TEXT("PalmNoGrove"));
        if (!bEnabled) return;
        const TCHAR* const Names[] = {TEXT("CoralFan"), TEXT("KeysCoco"), TEXT("PierFan")};
        static_assert(UE_ARRAY_COUNT(Names)==Count);
        for (int32 I=0; I<Count; ++I)
        {
            Species[I].Bark = PalmFurniture::Start(*(FString(Names[I])+TEXT("Trunk")));
            Species[I].Leaves = PalmFurniture::Start(*(FString(Names[I])+TEXT("Crown")));
        }
    }

    // Keep the coverage of the narrow fingers of the frond as it recedes.
    // Change alpha only. The atlas has separate colours for sunlit and old leaves.
    static UStaticMesh* MakeCrown(UObject& Owner, PalmFurniture::FKit& Kit)
    {
        auto& Diffuse = Kit.Chain[0];
        if (!Diffuse.Mips.Num() || Diffuse.Mips[0].Num()!=Diffuse.W*Diffuse.H*4) return nullptr;
        TArray<FColor> Alpha;
        Alpha.SetNumUninitialized(Diffuse.W*Diffuse.H);
        for (int32 I=0; I<Alpha.Num(); ++I)
            Alpha[I]=FColor(Diffuse.Mips[0][4*I+3],0,0,255);
        PalmPicture::FSizes Mask;
        PalmPicture::Shrink(MoveTemp(Alpha),Diffuse.W,Diffuse.H,PalmPicture::EUse::Cover,Mask,.333f);
        if (Diffuse.Mips.Num()!=Mask.Mips.Num()) return nullptr;
        for (int32 L=1; L<Mask.Mips.Num(); ++L)
        {
            const auto& Plane=Mask.Mips[L];
            auto& Colour=Diffuse.Mips[L];
            if (Colour.Num()!=4*Plane.Num()) return nullptr;
            for (int32 I=0; I<Plane.Num(); ++I) Colour[4*I+3]=Plane[I];
        }
        auto* D = PalmPicture::Make(Diffuse,false);
        auto* N = PalmPicture::Make(Kit.Chain[1],false);
        auto* A = PalmPicture::Make(Kit.Chain[2],false);
        if (!D || !N || !A) return nullptr;
        UMaterialInterface* const Leaves= PalmRangeSurface::Skin(&Owner,D,N,A,true);
        if (!Leaves) return nullptr;
        UMaterialInterface* Slots[]{Leaves};
        return Kit.Geometry.Mesh(&Owner, MakeArrayView(Slots));
    }

    // Three overlapping rectangles per cross section leave the corners
    // free. Follow the bent stem. No canopy, shadow or flat leaf blocks a car.
    static TArray<FBox> Trunk(TConstArrayView<FCut> Cuts)
    {
        TArray<FBox> Boxes;
        for (int32 I=1; I<Cuts.Num(); ++I)
        {
            const auto& A=Cuts[I-1];
            const auto& B=Cuts[I];
            // The coconut leans up to 26 cm per slice. One wide bounding
            // box for that sloping section used to block an empty sidewalk.
            const double Span=FMath::Max(FMath::Abs(A.X-B.X),FMath::Abs(A.Y-B.Y));
            const int32 Steps=FMath::Clamp(FMath::CeilToInt(Span/(.18*FMath::Min(A.R,B.R))),1,8);
            const FVector Start(A.X,A.Y,A.Z), End(B.X,B.Y,B.Z);
            const FVector Delta=(End-Start)/double(Steps);
            for (int32 J=0; J<Steps; ++J)
            {
                const FVector C=.5*(Start+Delta*(J+.5));
                const double R=.5*FMath::Lerp(A.R,B.R,(J+.5)/Steps);
                // Adjacent shapes must overlap in Z: rays along a shared
                // face can otherwise pass through a microscopic open seam.
                const double D=.25*Delta.Z+.28;
                const auto Add = [&](double W,double H)
                {
                    const double X=.25*FMath::Abs(Delta.X);
                    const double Y=.25*FMath::Abs(Delta.Y);
                    Boxes.Emplace(FBox::BuildAABB(C,FVector(X+R*W,Y+R*H,D)));
                };
                Add(.74,.74); Add(.40,.98); Add(.98,.40);
            }
        }
        return Boxes;
    }

    void Install(AActor& Holder, const FVector& Origin)
    {
        if (!bEnabled) return;
        const double BeginTime=FPlatformTime::Seconds();
        const TConstArrayView<FCut> Profiles[] = {MakeArrayView(CoralFan),MakeArrayView(KeysCoco),MakeArrayView(PierFan)};
        static_assert(UE_ARRAY_COUNT(Profiles)==Count);
        int32 Units=0, Planted=0;
        for (int32 I=0; I<Count; ++I)
        {
            auto& Pair=Species[I];
            auto Tr=Pair.Bark.Get(), Cr=Pair.Leaves.Get();
            if (!Tr || !Cr) continue;
            const auto Shapes=Trunk(Profiles[I]);
            Pair.Stem=Tr->Make(&Holder, Shapes);
            Pair.Crown=MakeCrown(Holder,*Cr);
            Units += Pair.Stem && Pair.Crown;
        }
        // Positions are local to this park. Ground is sampled in this map;
        // don't plant onto an awning, a path on a steep bank or a missing tile.
        struct FSite { ETree Kind; double X, Y, Yaw, Scale; };
        const FSite Sites[] = {
            {Silver, -1370., -1145., 12., 0.770},
            {Silver, 805., -1445., 58., 0.800},
            {Coconut, 2025., -2904., 143., 1.018},
            {Fan, 2760., -1105., 44., 0.875},
            {Silver, 2390., 880., -33., 0.910},
            {Coconut, 3625., 1160., 48., 0.925}
        };
        UWorld& World=*Holder.GetWorld();
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmGroveGround),true,&Holder);
        const FCollisionObjectQueryParams Terrain(ECC_WorldStatic);
        for (const FSite& Site : Sites)
        {
            FPair& Pair=Species[Site.Kind];
            if (!Pair.Stem || !Pair.Crown) continue;
            const FVector At=Origin+FVector(Site.X,Site.Y,0.);
            FHitResult Hit;
            if (!World.LineTraceSingleByObjectType(Hit,At+FVector(0.,0.,157.),At-FVector(0.,0.,112.),Terrain,Query)
                || Hit.bStartPenetrating || Hit.ImpactNormal.Z<.95 || Hit.ImpactPoint.Z>86.) continue;
            const double R=Profiles[Site.Kind][0].R*Site.Scale;
            const double Embed=FMath::Min(.25*R,R*FMath::Sqrt(FMath::Max(0.,1.-FMath::Square(Hit.ImpactNormal.Z)))+4.);
            FVector Root=Hit.ImpactPoint-FVector(0.,0.,Embed);
            const FTransform Pose(FRotator(0.,Site.Yaw,0.),Root,FVector(2.*Site.Scale));
            auto* Wood=Place(Holder,Pair.Stem,Pose,true,0.f);
            if (!Wood) continue;
            auto* Leaves=Place(Holder,Pair.Crown,Pose,false,0.f);
            if (!Leaves) { Wood->DestroyComponent(); continue; }
            Wood->ComponentTags.Add(TEXT("GroveTrunk"));
            Leaves->ComponentTags.Add(TEXT("GroveCrown"));
            Leaves->SetCastShadow(true);
            ++Planted;
            if (FParse::Param(FCommandLine::Get(),TEXT("PalmShopSurvey")))
            {
                int32 Stopped=0, Clear=0;
                FCollisionQueryParams Test(SCENE_QUERY_STAT(PalmGroveStem),false);
                for (const int32 Ring : {1,3,5})
                {
                    const auto& Cut=Profiles[Site.Kind][Ring];
                    const FVector P=Pose.TransformPosition(.5*FVector(Cut.X,Cut.Y,Cut.Z));
                    for (const FVector& U : {FVector::ForwardVector,FVector::RightVector})
                    {
                        const FVector Arm=U*(2.*Cut.R*Site.Scale);
                        const FVector Off=FVector::CrossProduct(Arm,FVector::UpVector)*.75;
                        FHitResult Probe;
                        Stopped+=Wood->LineTraceComponent(Probe,P+Arm,P-Arm,Test);
                        Clear+=!Wood->LineTraceComponent(Probe,P+Arm+Off,P-Arm+Off,Test);
                    }
                }
                int32 Hits=0, Free=0, Rays=0;
                const auto Profile=Profiles[Site.Kind];
                for (int32 Index=1; Index<Profile.Num(); ++Index)
                {
                    const FCut& A=Profile[Index-1];
                    const FCut& B=Profile[Index];
                    for (const double Fraction : {0.0, .5, 1.0})
                    {
                        const FVector P=Pose.TransformPosition(.5*FMath::Lerp(FVector(A.X,A.Y,A.Z),FVector(B.X,B.Y,B.Z),Fraction));
                        const double Radius=FMath::Lerp(A.R,B.R,Fraction)*Site.Scale;
                        for (int32 Direction=0; Direction<4; ++Direction)
                        {
                            const FVector U=FRotator(0.,45.*Direction,0.).Vector();
                            const FVector Arm=U*(2.*Radius);
                            const FVector Off=FVector::CrossProduct(Arm,FVector::UpVector)*.75;
                            FHitResult Probe;
                            Hits+=Wood->LineTraceComponent(Probe,P+Arm,P-Arm,Test);
                            Free+=!Wood->LineTraceComponent(Probe,P+Arm+Off,P-Arm+Off,Test);
                            Free+=!Wood->LineTraceComponent(Probe,P+Arm-Off,P-Arm-Off,Test);
                            ++Rays;
                        }
                    }
                }
                UE_LOG(LogTemp,Display,TEXT("PALM_GROVE_RINGS kind=%d at=(%.0f,%.0f) trunk=%d/%d clear=%d/%d"),
                    int32(Site.Kind),Root.X,Root.Y,Hits,Rays,Free,2*Rays);
                UE_LOG(LogTemp, Display,TEXT("PALM_GROVE_CHECK kind=%d trunk=%d/6 clear=%d/6 crown=%d"),
                    int32(Site.Kind),Stopped,Clear,int32(Leaves->GetCollisionEnabled()));
            }
            UE_LOG(LogTemp, Display, TEXT("PALM_TREE kind=%d root=(%.1f,%.1f,%.1f) ground=%.1f scale=%.2f trunk=%d leaves=%d"),
                int32(Site.Kind),Root.X,Root.Y,Root.Z,Hit.ImpactPoint.Z,Site.Scale,int32(Wood->GetCollisionEnabled()),int32(Leaves->GetCollisionEnabled()));
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_GROVE species=%d planted=%d wanted=%d ms=%.1f"),
            Units,Planted,int32(UE_ARRAY_COUNT(Sites)),(FPlatformTime::Seconds()-BeginTime)*1000.);
    }
};
}
