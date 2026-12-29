// Included from PalmArmory.cpp. An open-sided service bench at the blank
// rear of the showroom. Same hand and units as FFitout, but facing out back.
// The access aisle remains open between the trolley and the storage cart.
#include "PalmDelivery.inl"
#include "PalmRimRack.inl"

namespace TideShop
{
struct FServiceBay
{
    FDelivery Stock;
    enum EItem : int32
    {
        RackFrame, ToolChest, Toolbox, Trolley, FieldBox, Tube, Can, Basket, Switch,
        Alarm, Power, Drum, Dolly, Ladder, Slab, Wall, Shutter, Awning, Signs, Items
    };
    TFuture<TSharedPtr<PalmFurniture::FKit>> Jobs[Items];
    TSharedPtr<PalmFurniture::FKit> Kits[Items];
    UStaticMesh* Shapes[Items]{};
    bool bEnabled = false;

    void Begin()
    {
        bEnabled = !FParse::Param(FCommandLine::Get(), TEXT("PalmNoServiceBay"));
        if (!bEnabled) return;
        Stock.Begin();
        const TCHAR* const Names[] = {TEXT("BayRack"), TEXT("BayToolChest"), TEXT("BayToolbox"), TEXT("BayTrolley"),
            TEXT("BayFieldBox"), TEXT("BayTube"), TEXT("BayCan"), TEXT("BayBasket"), TEXT("BaySwitch"),
            TEXT("BayAlarm"), TEXT("BayPower"), TEXT("BayDrum"), TEXT("BayDolly"), TEXT("BayLadder"),
            TEXT("BaySlab"), TEXT("BayWall"), TEXT("BayShutter"), TEXT("BayAwning"), TEXT("BaySigns")};
        static_assert(UE_ARRAY_COUNT(Names) == Items);
        for (int32 I = 0; I < Items; ++I) Jobs[I] = PalmFurniture::Start(Names[I]);
    }

    static int32 Treads(double Height)
    {
        return FMath::Clamp(FMath::CeilToInt(Height / 19.) - 1, 0, 4);
    }

    static void Construction(FFitout& Bay, double Height)
    {
        FPalmModel& M = Bay.M;
        M.bInside = false;
        FDelivery::Worktop(M);
        FDelivery::Concrete(Bay);
        const auto Beam = [&](FVector C, FVector E, Ink Tone, bool bSolid = false, float Fade = 1.f)
        {
            if (bSolid) Bay.Solid(C, E, Tone, Fade);
            else M.Box(C, E, Tone, Fade);
            Bay.Shut(C, E, Tone, Fade);
        };
        // The structural pad, steps and roof are never distance culled.
        // The thin scanned slab above this concrete has its walking face at 0.
        Beam({0., -51., 212.}, {404., 47., 212.}, Ink::Slate);
        Bay.Blockers.Emplace(FBox::BuildAABB(Local(0., -49., 212.), FVector(212., 404., 49.)));
        const int32 Steps = Treads(Height);
        for (int32 I = 1; I <= Steps; ++I)
        {
            const double H = Height * I / (Steps + 1.), Run = 31. * I;
            Beam({216., -H - 37., 408.5 + Run}, {466., 37., 15.5}, Ink::Ash, true, .86f);
            Beam({666.5 + Run, -H - 37., 212.}, {15.5, 37., 212.}, Ink::Ash, true, .86f);
            Beam({216., .08 - H, 420.5 + Run}, {465., .08, 2.}, Ink::Amber);
            Beam({678.5 + Run, .08 - H, 212.}, {2., .08, 211.}, Ink::Amber);
        }
        Beam({0., 277., 328.}, {408., 7., 6.}, Ink::Teal, true);
        Beam({0., 282., 334.4}, {408., 1.35, .55}, Ink::Cream);
        Beam({0., 269.5, 331.}, {408., .8, 4.}, Ink::Coal);
        Beam({0., 280., 3.}, {404., 8., 4.}, Ink::Steel, true);
        for (double R : {-390., 390.})
        {
            Beam({R, 135., 319.}, {6., 135., 6.}, Ink::Teal, true);
            Beam({R, 5., 319.}, {9., 5., 9.}, Ink::Slate, true);
            for (double H : {27., 37., 47., 57.}) Beam({R, H, 319.}, {6.2, 2., 6.2}, Ink::Amber);
            M.Pipe({R, 205., 319.}, {R, 272., 248.}, 4.8, Ink::Steel, .85f, 6);
            M.Pipe({R, 201., 319.}, {R * .83, 274., 319.}, 4.1, Ink::Steel, .85f, 6);
        }
        for (double R : {-398., -242., -82., 79., 239., 398.})
            M.Pipe({R, 285., 4.}, {R, 272., 328.}, 5.8, Ink::Slate, .9f, 4);
        for (double D : {76., 154., 231.})
            Beam({0., 284. - .037 * D, D}, {399., 2., 2.}, Ink::Steel);
        // A camera rising above a character must not pass through the canopy.
        for (int32 I = 0; I < 4; ++I)
            Bay.Blockers.Emplace(FBox::BuildAABB(Local(0., 292.4 - I*3.25, 38.25 + I*88.5), FVector(44.25, 409., 3.6)));
        for (double R : {-243., 68., 252.})
        {
            for (double By : {-36., 36.})
                M.Pipe({R + By, 267., 145.}, {R + By, 284., 153.}, .59, Ink::Coal, 1.f, 4);
            Beam({R, 268., 145.}, {49., 1.4, 7.2}, Ink::Steel);
            for (double Off : {-3.7, 3.7}) Bay.Band({R, 263.25, 145. + Off}, {42., .27, 1.26}, Ink::Warm);
        }

        // The roller shutter is closed. Its box and jambs take a collision
        // before a lens reaches the corrugations. The sign clears the hood.
        Beam({249., 117., 5.}, {130., 117., 1.}, Ink::Coal);
        Bay.Blockers.Emplace(FBox::BuildAABB(Local(249., 116., 4.), FVector(4.3, 129., 116.)));
        Beam({249., 236., 10.}, {138., 7., 7.}, Ink::Slate, true);
        Beam({249., 3., 9.}, {132., 3., 4.}, Ink::Steel, true);
        for (double R : {116., 382.})
        {
            Beam({R, 116., 10.}, {4., 116., 5.}, Ink::Slate, true);
            Beam({R + (R < 150. ? 2. : -2.), 116., 15.4}, {.7, 116., .5}, Ink::Chrome);
            for (double H : {11., 64., 139., 207.}) Beam({R, H, 16.}, {.7, .7, .4}, Ink::Coal);
        }
        for (double R : {190., 305.})
        {
            Beam({R, 24., 12.}, {8., 1.3, 1.}, Ink::Steel);
            for (double By : {-7., 7.}) Beam({R + By, 24., 10.}, {1., 1.7, 2.}, Ink::Coal);
        }
        Beam({-143., 71., 4.}, {257., 4., .78}, Ink::Teal);
        Beam({-143., 77., 4.}, {257., 1., .78}, Ink::Amber);
        Beam({-143., 13., 5.}, {257., 13., 1.5}, Ink::Slate, true);
        // Folded borders behind the enamel. Keep all plates out of the aisle.
        Beam({-120., 205., 5.}, {73., 48.6, .86}, Ink::Slate);
        Beam({248., 256., 12.}, {33., 22., 3.}, Ink::Teal);
        Beam({392., 167., 329.}, {16., 10.8, 3.8}, Ink::Coal, true);
        for (FVector C : {FVector(141., 183., 40.), FVector(356., 184., 49.), FVector(140., 119., 33.)})
            Beam({-399.5, C.Y, C.X}, {1.14, C.Z * .66 + 1., C.Z + 1.}, Ink::Slate);
        // Cabinet bench, braced underneath. Objects sit on the steel plate,
        // not on an invisible slab. Uprights and work surface stop the body.
        Beam({-119., 89., 48.}, {111., 3., 38.}, Ink::Slate, true);
        Beam({-119., 88., 86.4}, {111., 1.6, .65}, Ink::Chrome);
        Beam({-119., 16., 48.}, {102., 1.5, 31.}, Ink::Walnut, true);
        for (double R : {-222., -16.})
        {
            for (double D : {16., 79.})
            {
                Beam({R, 43., D}, {3., 43., 3.}, Ink::Teal, true);
                Beam({R, 3., D}, {3.6, 3., 3.6}, Ink::Coal);
            }
            M.Pipe({R, 24., 19.}, {R, 84., 77.}, 1.9, Ink::Slate, .76f, 5);
        }
        // Wall raceway, clips, cord and shelf-level rub strip.
        for (double Up : {252., 257.})
        {
            M.Pipe({-397., Up, 6.}, {-210., Up, 6.}, 1.18, Ink::Steel, .88f, 6);
            M.Pipe({-397., Up, 6.}, {-397., Up, 245.}, 1.18, Ink::Steel, .88f, 6);
            M.Pipe({-397., Up, 245.}, {-397., 192., 245.}, 1.18, Ink::Steel, .88f, 6);
        }
        for (double D : {42., 112., 176., 229.}) Beam({-397., 255., D}, {1.6, 5., 1.}, Ink::Coal);
        for (double D : {84., 112.}) Beam({-399., 59., D}, {2., 59., 1.6}, Ink::Teal);
        for (double R : {-274., 151.})
            for (int32 I = 0; I < 5; ++I) Beam({R, .04, 166. + I * 52.}, {2., .06, 15.}, Ink::Amber, false, .8f);
    }

    void Install(AActor& Holder, const FTransform& Front, TConstArrayView<UMaterialInterface*> Skins,
        TArray<FWeakObjectPtr>* Turf = nullptr)
    {
        if (!bEnabled) return;
        const double StartTime = FPlatformTime::Seconds();
        UWorld& World = *Holder.GetWorld();
        const FVector Foot = Front.TransformPosition(Local(-290., 0., -790.));
        FTransform Frame(FRotator(0., Front.Rotator().Yaw + 180., 0.), FVector(Foot.X, Foot.Y, 0.));
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmServiceGround), true, &Holder);
        const FCollisionObjectQueryParams Ground(ECC_WorldStatic);
        double High = -1000., Low = 1000.;
        for (int32 R = -400; R <= 680; R += 40)
            for (int32 D = 8; D <= 428; D += 30)
            {
                const FVector At = Frame.TransformPosition(Local(R, 0., D));
                FHitResult Hit;
                if (!World.LineTraceSingleByObjectType(Hit, At + FVector(0.,0.,135.), At - FVector(0.,0.,100.), Ground, Query)
                    || Hit.bStartPenetrating || Hit.ImpactNormal.Z < .70) continue;
                const double Floor = Hit.ImpactPoint.Z;
                if (Floor < -50. || Floor > 90.) continue;
                Low = FMath::Min(Low, Floor);
                High = FMath::Max(High, Floor);
            }
        if (Low > High)
        {
            UE_LOG(LogTemp, Warning, TEXT("PALM_SERVICE no support"));
            return;
        }
        const double Pad = High + 5.;
        Frame.AddToTranslation(FVector(0., 0., Pad));
        FFitout Bay;
        Construction(Bay, Pad - Low);
        // Close the return where the tiled back of the range meets the pad.
        Bay.Blockers.Emplace(FBox::BuildAABB(Local(-405., 143., 210.), FVector(211., 4., 145.)));
        Bay.Blockers.Emplace(FBox::BuildAABB(Local(0., 143., 0.), FVector(3.4, 404., 145.)));
        int32 Tris = 0, Placed = 0, SolidCount = 0;
        // Fail without leaving the player up against an invisible object.
        // Collision is in mesh space so it rotates with the carts and ladder.
        TArray<FBox> Bounds[Items];
        auto Hull = [&](EItem I, double X, double Y, double H)
        {
            Bounds[I].Emplace(FBox::BuildAABB(FVector(0., 0., H*.5), FVector(X, Y, H*.5)));
        };
        Hull(RackFrame, 25.2, 54.9, 214.1);
        Hull(ToolChest, 20.4, 34.3, 65.2);
        Hull(Toolbox, 13.5, 20., 30.5);
        Hull(Can, 16.8, 13.4, 31.8);
        Hull(Trolley, 37.7, 63.7, 96.5);
        Hull(FieldBox, 26.9, 40.8, 30.1);
        Hull(Switch, 19.9, 23.1, 50.3);
        Hull(Power, 28.2, 40.9, 57.7);
        Hull(Drum, 24.6, 24.6, 88.);
        Hull(Dolly, 55.1, 80.2, 137.7);
        Hull(Ladder, 8.9, 33.1, 213.5);
        for (int32 I = 0; I < Items; ++I)
        {
            Kits[I] = Jobs[I].Get();
            if (!Kits[I] || (Shapes[I] = Kits[I]->Make(&Holder, Bounds[I])) == nullptr)
            {
                UE_LOG(LogTemp, Warning, TEXT("PALM_SERVICE missing part=%d"), I);
                return;
            }
        }
        FRimRack Rack;
        Rack.Build(Bay);
        const FPalmCast Steelwork = FPalmCast::Of(Bay.M);
        auto* FloorOwner = Place(Holder, Steelwork.Mesh(&Holder, Skins, Bay.Blockers), Frame, true, 0.f);
        if (!FloorOwner) return;
        Rack.Hang(Holder, Frame);
        const double Run = 31.*Treads(Pad-Low);
        if (Turf)
        {
            // Hide procedural grass only beneath the foundation and its steps.
            const FWeakObjectPtr Key(FloorOwner);
            Turf->Add(Key);
            const double Margin = Run+12.;
            const FBox Paved(FVector(-10.,-682.-Margin,-185.),FVector(424.+Margin,416.,180.));
            ALandscapeProxy::AddExclusionBox(Key, Paved.TransformBy(Frame));
        }
        Tris += Steelwork.Tris;
        const auto Put = [&](EItem I, const FTransform& Relative, bool bStock = false)
        {
            const bool bBody = !bStock && Bounds[I].Num() > 0;
            const bool bFar = bBody || I >= Slab;
            if (auto* Part = Place(Holder, Shapes[I], Relative * Frame, bBody, bFar ? 0.f : 2970.f))
            {
                Part->ComponentTags.Add(TEXT("PalmService"));
                Part->SetCastShadow(I != Tube && I != Signs && I != Slab);
                Tris += Kits[I]->Geometry.Tris;
                ++Placed;
                SolidCount += bBody;
            }
        };
        const auto Pose = [](double R, double U, double D, double Yaw = 0.)
        {
            return FTransform(FRotator(0., Yaw, 0.), Local(R, U, D));
        };
        for (EItem Panel : {Slab, Wall, Shutter, Awning, Signs}) Put(Panel, FTransform::Identity);
        // Shelf heights come from the converted mesh. The lower case projects
        // a little over the rail. Loose stock shares the rack's solid hull.
        for (double R : {-306., 55.})
        {
            const double Hand = R > 0. ? -1. : 1.;
            Put(RackFrame, Pose(R, 0., 41.));
            Put(FieldBox, Pose(R, 13.41, 44.), true);
            Put(Basket, Pose(R - 21.*Hand, 64., 41., 2.*Hand), true);
            Put(Can, Pose(R + 26.*Hand, 64., 42., -5.*Hand), true);
            Put(R > 0. ? Toolbox : Basket, Pose(R - 20.*Hand, 114.64, 40., -4.*Hand), true);
            Put(Can, Pose(R + 24.*Hand, 114.64, 41., 6.*Hand), true);
            Put(R > 0. ? Basket : Toolbox, Pose(R + 18.*Hand, 165.26, 40., 1.5*Hand), true);
            if (R > 0.) Put(Basket, Pose(R - 11., 213.15, 41., -8.), true);
        }
        Put(ToolChest, Pose(-165., 92., 46., 4.));
        Put(Toolbox, Pose(-61., 92., 55., -12.));
        Put(FieldBox, Pose(-120., 17.5, 48.));
        const FTransform Cart = Pose(71., 0., 182., -11.);
        Put(Trolley, Cart);
        Put(Can, Pose(-23., 90.1, 3., 11.) * Cart);
        Put(Dolly, Pose(-286., 0., 281.));
        Put(Ladder, Pose(-391., 0., 211., -90.));
        Put(Switch, Pose(-379., 138., 269., -90.));
        Put(Alarm, Pose(-399., 143., 86., -90.));
        Put(Power, Pose(293., 0., 66., -10.));
        Put(Drum, Pose(360., 0., 144., 27.));
        Stock.Put(Holder, Frame);
        Stock.Plant(Holder, Frame, Run, Turf);
        for (double R : {-243., 68., 252.})
            for (double D : {141.3, 148.7}) Put(Tube, Pose(R, 263.4, D));
        Lamp(Holder, Frame, Local(-210., 259., 147.), Local(-151., 113., 76.),
            FLinearColor(1.f,.79f,.60f), 95.f, 322.f, false, 36.f, 65.f);
        Lamp(Holder, Frame, Local(205., 259., 147.), Local(176., 79., 135.),
            FLinearColor(.74f,.88f,1.f), 76.f, 344.f, false, 35.f, 66.f);
        UE_LOG(LogTemp, Display, TEXT("PALM_SERVICE kits=%d placed=%d solids=%d tris=%d low=%.2f high=%.2f pad=%.2f ms=%.1f"),
            int32(Items), Placed, Bay.Blockers.Num()+SolidCount, Tris, Low, High, Pad, (FPlatformTime::Seconds()-StartTime)*1000.);
        if (FParse::Param(FCommandLine::Get(), TEXT("PalmShopSurvey")))
        {
            // Test actual world responses, including the passage between carts.
            auto Stops = [&](double R, double U, double D, double End, double Radius, ECollisionChannel Channel)
            {
                const FVector A = Frame.TransformPosition(Local(R,U,D)), B = Frame.TransformPosition(Local(R,U,End));
                FHitResult Hit;
                return int32(World.SweepSingleByChannel(Hit, A, B, FQuat::Identity, Channel, FCollisionShape::MakeSphere(Radius)));
            };
            UE_LOG(LogTemp, Display, TEXT("PALM_YARD_CHECK rocker=%d tyre=%d lane=%d"),
                Stops(-336., 39., 543., 480., 8., ECC_Pawn), Stops(317., 26., 276., 219., 4., ECC_Camera),
                Stops(-140., 52., 712., 159., 35., ECC_Pawn));
            UE_LOG(LogTemp, Display, TEXT("PALM_VERGE_CHECK approach=%d turn=%d wall=%d sun=%d dry=%d"),
                Stops(-129., 72., 852., 334., 34., ECC_Pawn), Stops(203., 48., 773., 317., 34., ECC_Pawn),
                Stops(-349., 12., 918., 638.+Run, 4., ECC_Camera), Stops(397., 12., 790., 524.+Run, 4., ECC_Pawn),
                Stops(589., 12., 790., 524.+Run, 4., ECC_Pawn));
            UE_LOG(LogTemp, Display, TEXT("PALM_DELIVERY_CHECK ramp=%d seat=%d crate=%d trolley=%d sight=%d"),
                Stops(203., 46., 406., 113., 33., ECC_Pawn), Stops(466., 41., 133., 44., 8., ECC_Pawn),
                Stops(599., 29., 406., 322., 6., ECC_Pawn), Stops(448., 88., 390., 265., 7., ECC_Pawn),
                Stops(579., 56., 408., 312., 7., ECC_Camera));
            UE_LOG(LogTemp, Display, TEXT("PALM_SERVICE_CHECK aisle=%d floor=%d trolley=%d shelf=%d bench=%d camera=%d"),
                Stops(-129., 91., 398., 126., 34., ECC_Pawn), Stops(-129., 37., 398., 126., 33., ECC_Pawn),
                Stops(77., 73., 380., 167., 9., ECC_Pawn), Stops(-303., 95., 169., 31., 9., ECC_Pawn),
                Stops(-120., 89., 159., 70., 5., ECC_Pawn), Stops(-281., 97., 422., 218., 8., ECC_Camera));
        }
    }
};
}
