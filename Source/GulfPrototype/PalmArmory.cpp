#include "PalmArmory.h"

#include "PalmAction.h"
#include "PalmBean.h"
#include "PalmPierArms.h"
#include "PalmRiftTank.h"
#include "Math/RotationMatrix.h"
#include "PalmSound.h"
#include "Camera/CameraTypes.h"
#include "LandscapeProxy.h"
#include "CollisionQueryParams.h"
#include "Engine/HitResult.h"
#include "PalmModel.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PalmArmorySigns.inl"
#include "PalmArmoryFitout.inl"
#include "PalmPicture.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "PalmRangeSurface.inl"
#include "PalmFurniture.inl"
#include "PalmRangeBays.inl"
#include "PalmRangePaper.inl"
#include "PalmRangeMotor.inl"
#include "PalmRangeMotion.inl"

namespace TideShop
{
UStaticMeshComponent* Place(AActor& Holder, UStaticMesh* Shape, const FTransform& Pose, bool bBlocks, float Range)
{
    if (!Shape) return nullptr;
    UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(&Holder, NAME_None, RF_Transient);
    Holder.AddInstanceComponent(Part);
    Part->SetMobility(EComponentMobility::Movable);
    Part->SetupAttachment(Holder.GetRootComponent());
    Part->SetStaticMesh(Shape);
    Part->SetRelativeTransform(Pose.GetRelativeTransform(Holder.GetActorTransform()));
    if (bBlocks) Part->SetCollisionProfileName(TEXT("BlockAll"));
    else Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetGenerateOverlapEvents(false);
    Part->SetCanEverAffectNavigation(false);
    Part->SetReceivesDecals(false);
    Part->SetCastShadow(bBlocks);
    Part->SetVisibleInRayTracing(false);
    Part->bAffectDistanceFieldLighting = false;
    Part->bAffectDynamicIndirectLighting = false;
    if (Range > 0) Part->SetCachedMaxDrawDistance(Range);
    Part->RegisterComponent();
    return Part;
}

void Lamp(AActor& Holder, const FTransform& Frame, const FVector& From, const FVector& To,
          FLinearColor Tint, float Candela, float Radius, bool bFurnitureShadows = false)
{
    USpotLightComponent* Light = NewObject<USpotLightComponent>(&Holder, NAME_None, RF_Transient);
    Holder.AddInstanceComponent(Light);
    Light->SetMobility(EComponentMobility::Movable);
    Light->SetupAttachment(Holder.GetRootComponent());
    Light->SetIntensityUnits(ELightUnits::Candelas);
    Light->SetIntensity(Candela);
    Light->SetLightColor(Tint);
    Light->SetAttenuationRadius(Radius);
    Light->SetInnerConeAngle(38.f);
    Light->SetOuterConeAngle(67.f);
    Light->SetSourceRadius(17.f);
    Light->SetSpecularScale(.57f);
    Light->SetCastShadows(bFurnitureShadows);
    if (bFurnitureShadows)
    {
        Light->ShadowResolutionScale=.5f;
        Light->SetShadowBias(.32f);
    }
    Light->MaxDrawDistance = 4650.f;
    Light->MaxDistanceFadeRange = 1250.f;
    const FTransform Pose(Frame.TransformVectorNoScale(To-From).Rotation(), Frame.TransformPosition(From));
    Light->SetRelativeTransform(Pose.GetRelativeTransform(Holder.GetActorTransform()));
    Light->RegisterComponent();
}

}

#include "PalmPierLounge.inl"

TSharedPtr<FPalmArmory> FPalmArmory::Raise(AActor& Holder, TConstArrayView<UMaterialInterface*> Skins)
{
    using namespace TideShop;
    if (FParse::Param(FCommandLine::Get(), TEXT("NoTideArms"))) return {};
    // This strip is clear of the pedestrian path, café tables and palm trunks.
    // Build a level slab just above the highest corner of the lawn.
    const double Started = FPlatformTime::Seconds();
    const FVector Address(3160.,3880.,0.);
    double Top = -1000., Bottom = 1000.;
    // The paved walk crosses a low ridge. Do not discard samples over
    // 45 cm: that was precisely the band of land coming through the tile.
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(TideArmsGround), true, &Holder);
    const FCollisionObjectQueryParams Static(ECC_WorldStatic);
    for (int32 X = -600; X <= 1450; X += 50)
        for (int32 Y = -700; Y <= 700; Y += 50)
        {
            if (X > 800 && Y < 125) continue;
            if (X < 0 && FMath::Abs(Y - Door) > 210.) continue;
            const FVector At = Address + FVector(X, Y, 0.);
            FHitResult Hit;
            if (!Holder.GetWorld()->LineTraceSingleByObjectType(Hit, At + FVector(0,0,135),
                At - FVector(0,0,100), Static, Query) || Hit.bStartPenetrating || Hit.ImpactNormal.Z < .70) continue;
            const double Z = Hit.ImpactPoint.Z;
            if (Z < -50. || Z > 90.) continue;
            Top = FMath::Max(Top, Z);
            Bottom = FMath::Min(Bottom, Z);
        }
    if (Top < -50.) return {};
    auto Shop = MakeShared<FPalmArmory>();
    // At a distance the streamed heightfield sometimes only has its low
    // resolution proxy. Keep clearance over the lawn at this address.
    const double Deck = FMath::Max(59., Top) + 14.;
    const FTransform FramePose(FRotator(0.,180.,0.),Address+FVector(0.,0.,Deck));
    Shop->Frame = FramePose;
    FLounge Lounge;
    Lounge.Begin();
    FFitout Room;
    Room.Exterior();
    Room.SalesFloor();
    PalmRangeSurface::FCladding Veneer;
    FGallery{Room,Veneer,Room.M}.Build();
    const FPalmCast Finished = FPalmCast::Of(Room.M);
    auto* Shell = Place(Holder,Finished.Mesh(&Holder,Skins,Room.Blockers),FramePose,true,0.f);
    if (!Shell) return {};
    const FPalmCast Lining=FPalmCast::Of(Veneer.M);
    TArray<UMaterialInterface*> Coats{PalmRangeSurface::Finish(&Holder)};
    auto* Panels=Place(Holder,Lining.Mesh(&Holder,Coats),FramePose,false,4400.f);

    // Right of the steps, off the through path. This stand has its own
    // ground contact so it never uses the higher interior floor as a datum.
    const FVector PadPoint=Address+FVector(-317.,581.,0.);
    FHitResult Lawn;
    if (Holder.GetWorld()->LineTraceSingleByObjectType(Lawn,PadPoint+FVector(0,0,135),
        PadPoint-FVector(0,0,110),Static,Query) && !Lawn.bStartPenetrating && Lawn.ImpactNormal.Z>.72)
        Shop->StandPad(Holder,Skins,Lawn.ImpactPoint);
    Shop->Exhibit = FPalmRiftTank::Raise(Holder);
    Shop->Staff(Holder);
    // Two batched lenses for all the stalls. Both states are legible by
    // position at the divider, even in monochrome or with the HUD off.
    for (int32 State=0; State<2; ++State)
    {
        FPalmModel Lenses;
        const Ink Tint=State?Ink::Coral:Ink::Mint;
        for (int32 I=0; I<4; ++I)
        {
            const double R=Booth-223.5+149.*I;
            Lenses.Box({R,State?180.:187.,-607.94},{2.25,1.16,.14},Tint,1.22f,FPalmModel::Lamp);
            if (I==3) break;
            const double Mid=R+74.5;
            Lenses.Box({Mid+56.,103.92,-685.},{3.7,.21,.45},Tint,1.09f,FPalmModel::Lamp);
            for (double D : {-657.,-1393.})
            {
                const double Height=D>-800.?242.:228.;
                Lenses.Box({Mid-19.,Height,D+3.94},{1.27,8.58,.18},Tint,1.38f,FPalmModel::Lamp);
            }
        }
        auto* LampFace=Place(Holder,FPalmCast::Of(Lenses).Mesh(&Holder,Skins),FramePose,false,3930.f);
        if (LampFace) LampFace->SetVisibility(State==0);
        Shop->RangeLamps[State]=LampFace;
    }
    UStaticMesh* Card=Backing(Holder,Skins);
    UStaticMesh* Print=PrintSheet(Holder);
    UStaticMesh* Shape=Tear(Holder,Skins);
    UStaticMesh* Carrier=Trolley(Holder,Skins);
    int32 Operational=0;
    for (int32 I=0; I<3; ++I)
    {
        const FVector C = Local(Booth+(I-1)*149.,Bull,PlateDepth);
        auto* Plate = Place(Holder,Card,FTransform(C)*FramePose,true,3900.f);
        if (Plate)
        {
            Plate->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            Plate->SetCollisionResponseToAllChannels(ECR_Ignore);
            Plate->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
            Plate->SetCastShadow(false);
            auto* Sheet=Place(Holder,Print,FTransform(C)*FramePose,false,3900.f);
            if (Sheet) Sheet->AttachToComponent(Plate,FAttachmentTransformRules::KeepWorldTransform);
            Shop->Trucks[I]=Place(Holder,Carrier,FTransform(C)*FramePose,false,3900.f);
            Shop->Punctures[I]=Perforations(Holder,*Plate,Shape);
            if (Sheet && Shop->Trucks[I].IsValid() && Shop->Punctures[I].IsValid()) ++Operational;
        }
        Shop->Target[I] = Plate;
    }

    UE_LOG(LogTemp,Display,TEXT("PALM_BAYS built lanes=%d clad=%d tris=%d"),
        Operational,Panels?1:0,Lining.Tris);
    // The lawn's generated blades exceed the step height. Keep the three
    // footprints separate so the grass beside the door and behind the counter
    // survives. Rebuilding the shop must also release the old exclusion keys.
    auto Paving = [&](UObject* Owner, const FVector& Low, const FVector& High)
    {
        if (!Owner) return;
        const FWeakObjectPtr Key(Owner);
        Shop->TurfOwners.Add(Key);
        ALandscapeProxy::AddExclusionBox(Key, FBox(Address + Low, Address + High));
    };
    if (Shop->Exhibit)
        Paving(Shop->Exhibit->Foundation(), {-10.,855.,-200.}, {570.,1705.,500.});
    Paving(Shell, {-21.,-743.,-200.}, {807.,743.,500.});
    Paving(Shop->Target[0].Get(), {745.,113.,-200.}, {1491.,740.,500.});
    Paving(Shop->Target[1].Get(), {-817.,-351.,-200.}, {25.,41.,500.});

    // Use the meshes in the player's hands. These are display objects, never pickup actors.
    auto Mount = [&](const TCHAR* Id, FVector P, double Size, double Angle=0.)
    {
        UStaticMesh* Model = PalmAction::EquipmentMesh(FName(Id));
        if (!Model) return false;
        const FBoxSphereBounds Bounds=Model->GetBounds();
        const double Factor = Size / FMath::Max(.01,Bounds.BoxExtent.GetMax()*2.);
        const FQuat Spin = FRotator(0.,Angle,0.).Quaternion();
        const FVector Center=Local(P.X,P.Y,P.Z)-Spin.RotateVector(Bounds.Origin*Factor);
        const FTransform Asset(Spin,Center,FVector(Factor));
        return Place(Holder,Model,Asset*FramePose,false,2880.f) != nullptr;
    };
    const TCHAR* Names[] = {TEXT("W_pistol"),TEXT("W_revolver"),TEXT("W_smg"),TEXT("W_rifle"),
        TEXT("W_shotgun"),TEXT("W_rpg"),TEXT("W_grenade"),TEXT("PK_vest")};
    const double Lengths[] = {32.,36.,72.,93.,108.,133.,16.,49.};
    static_assert(UE_ARRAY_COUNT(Names) == PalmArmory::Bean && UE_ARRAY_COUNT(Lengths) == PalmArmory::Bean);
    FPalmModel Stripe;
    Stripe.Box({0,0,0},{42,1.5,1.6},Ink::Mint,1.26f,FPalmModel::Lamp);
    UStaticMesh* Highlight = FPalmCast::Of(Stripe).Mesh(&Holder, Skins);
    int32 Stocked = 0;
    for (int32 I=0; I<PalmArmory::Rows; ++I)
    {
        const FVector P=Rack(I);
        FVector Marker=Local(P.X,P.Y-27.,-713.);
        if (I == PalmArmory::Bean)
        {
            // Local +Z points along the bundle. Leave room for the short
            // stems before the binding and the splayed tips after it.
            const FQuat Tilt=FRotationMatrix::MakeFromZX(FVector(0.,-1.,.025),FVector(.94,0.,.34)).ToQuat();
            const FTransform Root(Tilt,Local(P.X-36.,P.Y-1.,P.Z));
            Stocked += int32(FPalmBeanGrip::Display(Holder,Skins,Root*FramePose,Shop->Produce));
            Marker=Local(P.X+17.,112.5,P.Z+28.8);
        }
        else if (I>=PalmArmory::Annex)
        {
            static_assert(UE_ARRAY_COUNT(PalmPegRest::Width)==PalmArmory::Rows-PalmArmory::Annex);
            const int32 Slot=I==PalmArmory::Blade?PalmArmory::Guns:PalmArmory::SlotOf(I);
            const FString Name=FString(TEXT("W_"))+PalmPierArms::MeshId(Slot);
            Stocked += int32(Mount(*Name,P,PalmPegRest::Width[I-PalmArmory::Annex],90.));
            Marker=Local(P.X+3.,P.Y-24.5,P.Z);
        }
        else Stocked += int32(Mount(Names[I],P,Lengths[I],I == PalmArmory::Vest ? 90. : 0.));
        const FRotator Heading(0.,I>=PalmArmory::Annex?90.:0.,0.);
        auto* Cue = Place(Holder,Highlight,FTransform(Heading,Marker)*FramePose,false,2200.f);
        if (Cue) Cue->SetVisibility(false);
        Shop->Signal[I] = Cue;
    }
    for (double R : {-1.,1.}) Mount(TEXT("W_grenade"),{60.+R*28.,225.,-712.},16.);
    for (double R : {-451.,-398.,-345.,-41.,12.,65.})
        Mount(TEXT("PK_ammo"),{R,116.,-589.},37.,90.);
    for (double R : {-302.,-97.})
        Mount(TEXT("PK_rounds"),{R,109.,-581.},26.,0.);
    const FLinearColor Warm(1.f,.79f,.57f), Cool(.62f,.86f,1.f);
    // Night exposure makes the paper and perforated board several stops
    // brighter than the pavement. Keep the rings and silhouettes legible.
    for (double R : {-465.,-92.})
        Lamp(Holder,FramePose,Local(R,289.,-504.),Local(R,151.,-731.),Warm,68.f,585.f);
    Lamp(Holder,FramePose,Local(-354.,265.,-241.),Local(-592.,147.,-368.),Warm,104.f,443.f);
    for (double D : {-184.,-374.,-565.})
        Lamp(Holder,FramePose,Local(-499.,299.,D),Local(-657.,187.,D),Warm,56.f,388.f);
    for (double R : {Booth-149.,Booth,Booth+149.})
        Lamp(Holder,FramePose,Local(R,267.,-1178.),Local(R,Bull,PlateDepth),Cool,38.f,308.f);
    for (double R : {Booth-101.,Booth+101.})
        Lamp(Holder,FramePose,Local(R,252.,-535.),Local(R,126.,-754.),Warm,46.f,359.f);
    Lamp(Holder,FramePose,Local(Door,263.,83.),Local(Door,8.,109.),Warm,68.f,504.f);

    Lounge.Install(Holder,FramePose,Skins);
    UE_LOG(LogTemp,Display,TEXT("PALM_STORE built stock=%d targets=%d blockers=%d tris=%d top=%.1f low=%.1f floor=%.1f entry=%s ms=%.1f"),
        Stocked, int32(Shop->Target[0].IsValid()) + int32(Shop->Target[1].IsValid()) + int32(Shop->Target[2].IsValid()),
        Room.Blockers.Num(),Finished.Tris,Top,Bottom,FramePose.GetLocation().Z,*Shop->Entrance().ToCompactString(),
        (FPlatformTime::Seconds()-Started)*1000.);
    return Shop;
}

FPalmArmory::~FPalmArmory()
{
    for (const FWeakObjectPtr& Key : TurfOwners)
        ALandscapeProxy::RemoveExclusionBox(Key);
}

void FPalmArmory::Inspect(int32 Row, double Now, FMinimalViewInfo& View) const
{
    if (Row < 0 || Row >= PalmArmory::Rows) return;
    // The camera is just over the counter, outside the player's walkable
    // area. Both the key cap and the selected weapon remain real meshes.
    const FVector Item = TideShop::Rack(Row);
    const double Widths[] = {126., 133., 168., 193., 208., 239., 148., 173., 213., 222.,159.,190.,224.,126.,136.};
    static_assert(UE_ARRAY_COUNT(Widths) == PalmArmory::Rows);
    const double Push = FMath::SmoothStep(0., .36, Now - FocusStart);
    const double Wide = Widths[Row] * (1.05 - Push * .05);
    if (Row == PalmArmory::Bean)
    {
        const FVector Eye=TideShop::Local(Item.X-Wide*.177,Item.Y+67.,-527.);
        const FVector Look=TideShop::Local(0.,-67.,Item.Z+527.);
        View.Location=Frame.TransformPosition(Eye);
        View.Rotation=Frame.TransformVectorNoScale(Look).Rotation();
        View.FOV=float(2.*FMath::RadiansToDegrees(FMath::Atan(.5*Wide/Look.Size())));
        return;
    }
    if (Row>=PalmArmory::Annex)
    {
        // A shallow angle reveals the receiver bevels, sights and grip
        // panels. Leave the left third free for prices on a 16:9 screen.
        const double Distance = 132.;
        const double Lift = Row == PalmArmory::Blade ? 17. : 13.;
        const FVector Centre = TideShop::Local(Item.X, Item.Y+1.5, Item.Z+Wide*.161);
        const FVector Eye = Centre + TideShop::Local(Distance, Lift, 31.);
        const FVector Look = Centre - Eye;
        View.Location = Frame.TransformPosition(Eye);
        View.Rotation = Frame.TransformVectorNoScale(Look).Rotation();
        View.FOV = float(2.*FMath::RadiansToDegrees(FMath::Atan(.5*Wide/Look.Size())));
        return;
    }
    const double Forward = -549.;
    const double Distance = Forward - Item.Z;
    const double Centre = Item.X - Wide * .167;
    View.Location = Frame.TransformPosition(TideShop::Local(Centre, Item.Y + 1.5, Forward));
    View.Rotation = Frame.TransformVectorNoScale(-FVector::ForwardVector).Rotation();
    View.FOV = float(2. * FMath::RadiansToDegrees(FMath::Atan(.5 * Wide / Distance)));
}

FVector FPalmArmory::Entrance() const { return Frame.TransformPosition(TideShop::Local(TideShop::Door,0.,0.)); }
bool FPalmArmory::AtCounter(const FVector& Location) const
{
    const FVector P = Frame.InverseTransformPosition(Location);
    return P.X > -550. && P.X < -322. && P.Y > -121. && P.Y < 647. && P.Z > 23. && P.Z < 162.;
}
bool FPalmArmory::InShowroom(const FVector& Location) const
{
    const double Height = Location.Z - Frame.GetLocation().Z;
    return Height > -3. && Height < 350. && BeneathRoof(Location);
}
bool FPalmArmory::OnLine(const FVector& Location) const
{
    const FVector P = Frame.InverseTransformPosition(Location);
    return P.X >= -658. && P.X <= -313. && FMath::Abs(P.Y + TideShop::Booth) <= 252.
        && P.Z > 22. && P.Z < 154.;
}
bool FPalmArmory::Practice(const FVector& Location, const FVector& Direction, int32 Slot) const
{
    if (!Feed.Live() || !PalmArmory::RangeSafe(Slot) || !OnLine(Location)) return false;
    const FVector P = Frame.InverseTransformPosition(Location);
    const FVector V = Frame.InverseTransformVectorNoScale(Direction);
    if (V.X > -.84) return false;
    const FVector At = P + V * ((TideShop::PlateDepth - P.X) / V.X);
    return FMath::Abs(At.Y + TideShop::Booth) < 225. && At.Z > -10. && At.Z < 226.;
}

void FPalmArmory::Score(const FHitResult* Contact, int32 Slot, double Now)
{
    int32 Found = -1;
    LastShot = Now;
    ++Attempts;
    LastPoints = 0;
    for (int32 I=0; Contact && I<3; ++I)
    {
        UStaticMeshComponent* Plate = Target[I].Get();
        if (!Plate || Plate != Contact->GetComponent()) continue;
        const FVector At = Plate->GetComponentTransform().InverseTransformPosition(Contact->ImpactPoint);
        const double R = FMath::Sqrt(At.Y*At.Y + At.Z*At.Z);
        LastPoints=FPalmRangeFeed::Points(R);
        UPalmSound::Play(Plate,TEXT("impact_wood"),Contact->ImpactPoint,.27f,1.27f,UPalmSound::Passing);
        if (LastPoints==0) break;
        ScoreTotal += LastPoints;
        ++Hits;
        Found = I;
        break;
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_STORE range row=%d target=%d points=%d hits=%d attempts=%d total=%d"),
        PalmArmory::RowFor(Slot),Found,LastPoints,Hits,Attempts,ScoreTotal);
}
void FPalmArmory::Tick(double Now)
{
    Attend(Now);
    EasePad(Now);
    if (Exhibit && Exhibit->Busy()) Exhibit->Tick(Now);
    TrackPaper(Now);
}
