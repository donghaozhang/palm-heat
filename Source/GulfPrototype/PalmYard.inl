// Small canopy on the loading side, rocking chair in the shade, used tyres
// stacked flat. The main walk between both areas stays unobstructed.
namespace TideShop
{
struct FYard
{
    enum EPart : int32 { Deck, Landing, Wall, Shade, Fence, Rocker, Tyre, Total };
    TFuture<TSharedPtr<PalmFurniture::FKit>> Sources[Total];

    void Begin()
    {
        const TCHAR* const Names[] = {TEXT("YardDeck"), TEXT("YardStep"), TEXT("YardWall"), TEXT("YardShade"),
            TEXT("YardFence"), TEXT("YardRocker"), TEXT("YardTyre")};
        static_assert(UE_ARRAY_COUNT(Names)==Total);
        for (int32 I=0; I<Total; ++I) Sources[I]=PalmFurniture::Start(Names[I]);
    }

    static void Frame(FFitout& Bay)
    {
        FPalmModel& M=Bay.M;
        // Short return of the waiting area. The top belongs to the floor,
        // while the seat back, rocker skids and arms have individual bodies.
        M.Box({-327.,-37.,481.},{76.9,35.,56.9},Ink::Slate);
        Bay.Blockers.Add(FBox::BuildAABB(Local(-327.,-36.,481.),FVector(57.,77.,36.)));
        Bay.Blockers.Add(FBox::BuildAABB(Local(-405.,140.,538.),FVector(116.5,4.,142.)));
        M.Box({-400.3,36.,538.},{.8,1.4,115.9},Ink::Teal);
        for (double U : {17.,21.}) M.Box({-400.,U,538.},{1.2,.86,116.},Ink::Slate);
        for (double D : {443.,522.,615.}) M.Box({-398.7,19.,D},{.46,4.6,1.8},Ink::Steel);
        for (double D : {13.,251.})
        {
            const double Top=264.-D*.054;
            Bay.Solid({677.,Top*.5,D},{3.8,Top*.5,3.8},Ink::Teal);
            Bay.Solid({677.,6.,D},{5.,6.,5.},Ink::Slate);
            M.Pipe({677.,Top-56.,D},{623.,Top-3.,D},2.8,Ink::Teal,1.f,6);
            for (int32 I=0; I<4; ++I)
                M.Box({677.,28.+9.*I,D},{4.,1.72,4.},Ink::Amber);
        }
        for (int32 I=0; I<4; ++I)
        {
            const double D=33.+66.*I, U=265.-D*.053;
            M.Box({545.,U-4.3,D},{141.,3.,2.8},Ink::Steel);
            Bay.Blockers.Add(FBox::BuildAABB(Local(545.,U-2.2,D),FVector(33.,143.,5.8)));
        }
        M.Box({545.,248.5,264.},{143.,5.3,1.4},Ink::Teal);
        M.Box({545.,253.,265.5},{143.,.75,.34},Ink::Cream);
        M.Box({545.,243.6,264.},{143.,.52,2.2},Ink::Steel);
        for (double R : {411.,532.,664.})
            M.Pipe({R,261.,5.},{R,247.4,263.},2.4,Ink::Teal,.75f,4);
    }

    void Install(AActor& Holder, const FTransform& Base, TArray<FWeakObjectPtr>* Turf)
    {
        int32 Installed=0, Faces=0;
        for (int32 I=0; I<Total; ++I)
        {
            const auto Kit=Sources[I].Get();
            if (!Kit) continue;
            TArray<FBox> Parts;
            if (I==Rocker)
            {
                Parts.Add(FBox::BuildAABB(FVector(5.,0.,27.),FVector(30.,27.,19.)));
                Parts.Add(FBox::BuildAABB(FVector(-14.,0.,71.),FVector(9.,28.,26.)));
                for (double S : {-1.,1.})
                {
                    Parts.Add(FBox::BuildAABB({0.,25.*S,7.},{41.,3.,7.}));
                    Parts.Add(FBox::BuildAABB({4.,31.*S,56.},{22.,4.,11.}));
                }
            }
            if (I==Tyre)
            {
                // Box bands approximate the outside of the tread. Keep the
                // centre hole open for the camera and traces.
                for (double S : {-1.,1.})
                {
                    Parts.Add(FBox::BuildAABB({0.,24.5*S,30.},{8.24,5.5,12.}));
                    Parts.Add(FBox::BuildAABB({0.,0.,30.+24.5*S},{8.24,12.,5.5}));
                    for (double End : {-1.,1.})
                        Parts.Add(FBox::BuildAABB({0.,17.5*S,30.+17.5*End},{8.24,5.6,5.6}));
                }
            }
            auto* Shape=Kit->Make(&Holder,Parts);
            if (!Shape) continue;
            const auto Set = [&](const FTransform& Relative)
            {
                if (auto* Object=Place(Holder,Shape,Relative*Base,Parts.Num()>0,0.f))
                {
                    Object->ComponentTags.Add(TEXT("PalmYard"));
                    if (I==Rocker || I==Tyre) Object->CanCharacterStepUpOn=ECB_No;
                    ++Installed;
                    Faces+=Kit->Geometry.Tris;
                    if (I==Landing && Turf)
                    {
                        const FWeakObjectPtr Key(Object);
                        Turf->Add(Key);
                        const FBox Pad = FBox::BuildAABB(Local(-327.,0.,481.), FVector(65.,82.,146.));
                        ALandscapeProxy::AddExclusionBox(Key,Pad.TransformBy(Base));
                    }
                }
            };
            if (I==Rocker)
                Set(FTransform(FRotator(0.,-56.,0.),Local(-336.,0.,480.)));
            else if (I==Tyre)
            {
                for (int32 N=0; N<3; ++N)
                {
                    const FRotator Spin(90.,76.+N*103.,0.);
                    const FVector At=Local(316.+N*1.2,8.25+16.5*N,220.-N*1.6);
                    Set(FTransform(Spin,At-Spin.RotateVector(FVector(0.,0.,30.))));
                }
            }
            else Set(FTransform::Identity);
        }
        UE_LOG(LogTemp,Display,TEXT("PALM_YARD parts=%d expected=%d tris=%d"),Installed,int32(Total)+2,Faces);
    }
};
}
