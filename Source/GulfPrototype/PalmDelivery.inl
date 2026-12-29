// Alongside the service lane. Keep all freight out of the centre aisle.
#include "PalmYard.inl"

namespace TideShop
{
struct FDelivery
{
    struct FLocation
    {
        const TCHAR* Kit;
        double R, H, D, Angle;
        double Depth, Width, Tall;
    };

    static constexpr FLocation Sites[] = {
        {TEXT("StockSeat"),         466., 0.,    62.,   6., 76.58, 84.84,106.51},
        {TEXT("StockTransformer"),  616., 0.,    39.,   0., 43.20, 52.00,112.03},
        {TEXT("StockBin"),          546., 0.,   132.,  14., 55.63, 77.80, 90.62},
        {TEXT("StockBottle"),       633., 0.,   113.,  10., 33.74, 33.74, 55.38},
        {TEXT("StockSteel"),        452., 0.,   173.,  -5., 48.46, 48.82, 88.00},
        {TEXT("StockSalvage"),      628., 0.,   221., -17., 63.86, 63.39, 93.05},
        {TEXT("StockTote"),         541., 0.,   222.,  -8., 63.15, 45.72, 41.88},
        {TEXT("StockPorter"),       448., 0.,   274.,  11., 69.25, 59.33,140.25},
        {TEXT("StockFreight"),      600., 0.,   332.,  90.,116.63, 52.91, 46.40},
        {TEXT("StockStack"),        627.,46.39, 332.,  85., 40.80, 29.80, 26.42},
        {TEXT("StockParcel"),       571.,46.39, 332.,  88., 51.59, 38.70, 34.18},
        {TEXT("StockSack"),         504., 0.,   367.,   9., 69.96, 46.25, 17.99},
        {TEXT("StockCaution"),      296., 0.,   309., -70., 35.85, 30.01, 62.95}
    };
    static constexpr int32 Count = UE_ARRAY_COUNT(Sites);
    TFuture<TSharedPtr<PalmFurniture::FKit>> Pending[Count];

    FYard Yard;
    TFuture<TSharedPtr<PalmFurniture::FKit>> Beds[3];

    void Begin()
    {
        for (int32 I=0; I<Count; ++I) Pending[I] = PalmFurniture::Start(Sites[I].Kit);
        Yard.Begin();
        Beds[0] = PalmFurniture::Start(TEXT("VergeShade"));
        Beds[1] = PalmFurniture::Start(TEXT("VergeSun"));
        Beds[2] = PalmFurniture::Start(TEXT("VergeDry"));
    }

    static void Worktop(FPalmModel& M)
    {
        // A non-slip mat, socket rail, six sockets and a short ratchet.
        M.Box({-107.,92.16,63.},{19.,.16,16.},Ink::Coal);
        for (int32 I=0; I<17; ++I)
            M.Box({-124.5+I*2.16,92.33,63.},{.068,.03,15.7},Ink::Slate);
        M.Box({-107.,92.68,52.},{15.1,.33,2.1},Ink::Red);
        for (int32 I=0; I<6; ++I)
        {
            const float Radius = 1.05f+.16f*I, Top = 3.4f+.22f*I;
            const FVector Foot(-119.+4.8*I,93.01,52.);
            M.Lathe(Foot,{{Radius,0.f},{Radius,Top-.22f},{Radius-.16f,Top},{Radius*.67f,Top},
                {Radius*.67f,Top-.78f}},12,Ink::Chrome,1.1f,.72f);
            M.Lathe(Foot,{{Radius*.67f,Top-.74f},{0.f,Top-.74f}},6,Ink::Black);
        }
        const FVector Head(-118.,93.23,65.), End(-93.,93.23,72.);
        const FVector Line=(End-Head).GetSafeNormal();
        M.Pipe(Head,End,.64,Ink::Chrome,1.14f,10);
        M.Pipe(End-Line*10.,End,1.13,Ink::Wine,1.f,12);
        for (int32 I=0; I<7; ++I)
            M.Pipe(End-Line*(1.+I*1.3),End-Line*(1.25+I*1.3),1.19,Ink::Black,1.f,10);
        M.Lathe(Head-FVector(0.,.85,0.),{{2.25f,0.f},{2.43f,.23f},{2.43f,1.51f},{2.18f,1.8f},{0.f,1.8f}},16,Ink::Steel);
        M.Box(Head+FVector(0.,1.37,0.),{.63,.48,.63},Ink::Chrome);
        for (int32 I=0; I<3; ++I)
        {
            const FVector Down(-117.+I*4.65,92.36,74.-I*.48);
            M.Lathe(Down,{{1.25f,0.f},{1.25f,1.05f},{.60f,1.05f},{.60f,0.f}},6,Ink::Chrome);
        }
    }

    static void Concrete(FFitout& Bay)
    {
        FYard::Frame(Bay);
        Bay.M.Box({543.,-35.,212.},{138.95,31.7,211.95},Ink::Slate);
        Bay.Blockers.Emplace(FBox::BuildAABB(Local(543.,-34.,212.),FVector(212.,139.,34.)));
        for (int32 I=0; I<10; ++I)
            Bay.M.Box({671.,.16,19.+I*42.},{1.57,.11,13.},Ink::Amber);
        // Pegged steel frame behind the seat; no collision surface in front of it.
        Bay.Solid({543.,48.,4.},{139.,48.,3.8},Ink::Teal);
        for (double R : {409.,540.})
            Bay.Solid({R,56.,10.},{3.4,56.,2.},Ink::Slate);
        for (double U : {16.,91.}) Bay.M.Box({543.,U,9.62},{139.,1.,.58},Ink::Steel);
        // Drain is flush with the concrete.
        Bay.M.Box({594.,.08,393.},{49.,.07,8.},Ink::Coal);
        for (int32 I=0; I<25; ++I)
            Bay.M.Box({546.+4.*I,.23,393.},{.77,.14,8.},Ink::Steel);
    }

    // The two verge pieces stay beyond the last step. The third one
    // runs down the side wall and stops short of the palm. No blocking
    // billboard or plant card extends into the approach to the workbench.
    void Plant(AActor& Holder, const FTransform& Frame, double Run, TArray<FWeakObjectPtr>* Turf)
    {
        Yard.Install(Holder,Frame,Turf);
        const FVector SitesInBay[] = {Local(-349., 13., 638.+Run), Local(397., 13., 524.+Run), Local(589., 13., 524.+Run)};
        static_assert(UE_ARRAY_COUNT(SitesInBay) == UE_ARRAY_COUNT(Beds));
        int32 Installed=0, Tris=0;
        for (int32 I=0; I<3; ++I)
        {
            const auto Kit=Beds[I].Get();
            if (!Kit) continue;
            const FTransform Pose = FTransform(FRotator(0., I ? 0. : 90., 0.), SitesInBay[I]) * Frame;
            const FBox Rim = FBox::BuildAABB(FVector(0.,0.,-43.),FVector(37.,88.,49.));
            const FBox Soil = FBox::BuildAABB(FVector(0.,0.,-39.),FVector(43.,93.,135.));
            TArray<FBox> Solid{Rim};
            // Only the large, hard stones need to stop a foot or a camera.
            if (I==0) Solid.Emplace(FBox::BuildAABB(FVector(-4.,-37.,10.), FVector(15.,15.,10.)));
            if (I==1) Solid.Emplace(FBox::BuildAABB(FVector(-9.,27.,8.), FVector(12.,11.,8.)));
            if (I==2) Solid.Emplace(FBox::BuildAABB(FVector(-9.,-37.,6.), FVector(12.,13.,6.)));
            if (auto* Bed=Place(Holder,Kit->Make(&Holder,Solid),Pose,true,0.f))
            {
                Bed->ComponentTags.Add(TEXT("PalmVerge"));
                if (Turf)
                {
                    const FWeakObjectPtr Key(Bed);
                    Turf->Add(Key);
                    ALandscapeProxy::AddExclusionBox(Key,Soil.TransformBy(Pose));
                }
                ++Installed;
                Tris+=Kit->Geometry.Tris;
            }
        }
        UE_LOG(LogTemp,Display,TEXT("PALM_VERGE beds=%d expected=3 tris=%d"),Installed,Tris);
    }

    void Put(AActor& Holder, const FTransform& Frame)
    {
        int32 Installed=0, Tris=0;
        for (int32 I=0; I<Count; ++I)
        {
            const auto Kit = Pending[I].Get();
            if (!Kit) continue;
            const FLocation& Pos=Sites[I];
            const FTransform Pose(FRotator(0.,Pos.Angle,0.),Local(Pos.R,Pos.H,Pos.D));
            TArray<FBox> Hull;
            // Leave clear air above the armrests. Put the back in its own hull.
            if (I==0)
            {
                Hull.Add(FBox(FVector(-38.,-42.,0.),FVector(38.,42.,48.)));
                Hull.Add(FBox(FVector(-38.,-42.,47.),FVector(-21.,42.,106.)));
                for (double Hand : {-34.,34.})
                    Hull.Add(FBox::BuildAABB({0.,Hand,55.},{35.,7.,14.}));
            }
            else Hull.Add(FBox::BuildAABB({0.,0.,Pos.Tall*.5},{Pos.Depth*.5,Pos.Width*.5,Pos.Tall*.5}));
            if (auto* Object=Place(Holder,Kit->Make(&Holder,Hull),Pose*Frame,true,0.f))
            {
                Object->ComponentTags.Add(TEXT("PalmDelivery"));
                ++Installed;
                Tris+=Kit->Geometry.Tris;
            }
        }
        UE_LOG(LogTemp,Display,TEXT("PALM_DELIVERY installed=%d expected=%d tris=%d"),Installed,Count,Tris);
    }
};
}
