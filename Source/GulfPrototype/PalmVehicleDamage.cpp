#include "PalmVehicle.h"
#include "PalmClips.h"
#include "PalmCrashFx.h"
#include "PalmImpactFeedback.h"
#include "PalmReact.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MaterialShared.h"

namespace
{
FVector ContactVelocity(const FPalmRoadDynamics& Road, const FVector& Offset)
{
    return Road.Velocity + FVector(-Offset.Y, Offset.X, 0) * Road.YawRate;
}
constexpr int32 Front = 0, Rear = 1, Left = 2, Right = 3;

int32 GCarSkin = 1;
FAutoConsoleVariableRef CVarCarSkin(TEXT("palm.CarSkin"), GCarSkin,
    TEXT("1 = a car hit for the first time keeps its old skin until the one with the dents can be drawn; 0 = as before, the whole body is gone for a frame."), ECVF_Default);

/** SetMaterial has the engine draw nothing at all until the pipelines of the new material are ready, and that is a frame at least. */
void PutOnSkin(UStaticMeshComponent& Piece, int32 Slot, UMaterialInstanceDynamic* Skin)
{
    if (!GCarSkin)
    {
        Piece.SetMaterial(Slot, Skin);
        return;
    }
    if (Piece.OverrideMaterials.Num() <= Slot) Piece.OverrideMaterials.SetNumZeroed(Slot + 1);
    Piece.OverrideMaterials[Slot] = Skin;
}

FLinearColor PaintOf(const UStaticMeshComponent* Body)
{
    FLinearColor Paint(.22f, .22f, .22f);
    for (int32 Slot = 0; Body && Slot < Body->GetNumMaterials(); ++Slot)
        if (const UMaterialInterface* Skin = Body->GetMaterial(Slot); Skin && Skin->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Car Paint Color")), Paint)) break;
    return Paint;
}
}

float APalmVehicle::GetBodyDamage() const
{
    float Peak = 0.f;
    for (const FDamageZone& Zone : DamageZones) Peak = FMath::Max(Peak, Zone.Crush);
    return Peak;
}

float APalmVehicle::GetGlassDamage() const
{
    float Peak = 0.f;
    for (const FDamageZone& Zone : DamageZones) Peak = FMath::Max(Peak, Zone.Glazing);
    return Peak;
}

float APalmVehicle::GetWheelDamage() const
{
    float Peak = 0.f;
    for (const FRoadWheel& Wheel : RoadWheels) Peak = FMath::Max(Peak, Wheel.Damage);
    return Peak;
}

float APalmVehicle::GetPowerFactor() const
{
    const bool bMidEngine = ModelId == TEXT("Scythe") || ModelId == TEXT("VantaGT");
    const float AtEngine = DamageZones[bMidEngine ? Rear : Front].Crush;
    const float AtOtherEnd = DamageZones[bMidEngine ? Front : Rear].Crush;
    return 1.f - .50f * AtEngine * AtEngine - .12f * AtOtherEnd - .12f * GetWheelDamage();
}

void APalmVehicle::ReportImpact(const FHitResult& Hit, APalmVehicle* Other, float ObstacleRetention)
{
    const FVector N = Hit.ImpactNormal.GetSafeNormal2D();
    if (N.IsNearlyZero()) return;
    FVector Relative = ContactVelocity(Road, Hit.ImpactPoint - GetActorLocation());
    if (Other) Relative -= ContactVelocity(Other->Road, Hit.ImpactPoint - Other->GetActorLocation());
    const float Closing = FMath::Max(0.f, float(-FVector::DotProduct(Relative, N)));
    const float Tangential = FVector::VectorPlaneProject(Relative, N).Size2D();

    UPalmCrashFx* const Fx = Kind == EPalmVehicleKind::Car ? UPalmCrashFx::In(this) : nullptr;
    if (Fx && !Other && ObstacleRetention < .5f && UPalmCrashFx::IsHydrant(Hit.GetComponent())) ObstacleRetention = .5f;       // cast iron: it gives way, but not for nothing
    const float Share = Other ? Other->Road.MassKg / (Other->Road.MassKg + Road.MassKg) : ObstacleRetention;
    bool bBrokenHere = false, bBrokenThere = false;
    const auto Worn = [](const APalmVehicle* Car)
    {
        FVector2f Sum(0.f, 0.f);
        if (Car) for (const FDamageZone& Zone : Car->DamageZones) Sum += FVector2f(Zone.Crush, Zone.Glazing);
        return Sum;
    };
    const FVector2f WornHere = Worn(this), WornThere = Worn(Other);
    const bool bHere = DeformAt(Hit.ImpactPoint, N, Closing * Share, Tangential * ObstacleRetention,
                                Hit.GetActor(), bBrokenHere);
    const bool bThere = Other && Other->DeformAt(Hit.ImpactPoint, -N, Closing * (1.f-Share), Tangential,
                                                 this, bBrokenThere);
    const bool bAccepted = bHere || bThere;
    if (Fx)
    {
        // What the eye gets of it. Each car loses its own pieces, with the pace it had itself.
        const auto Show = [&](APalmVehicle& Car, const FVector& Out, float Into, float Along, const FVector2f& Was, const AActor* Against)
        {
            if (Car.Kind != EPalmVehicleKind::Car || !Car.ModelRoot) return;
            const FTransform& Model = Car.ModelRoot->GetComponentTransform();
            const FVector Way = Model.InverseTransformVectorNoScale(Out).GetSafeNormal2D();
            const FVector2f Is = Worn(&Car);
            FPalmBlow Blow;
            Blow.At = Hit.ImpactPoint;
            Blow.At.Z = FMath::Clamp(Blow.At.Z, Model.GetLocation().Z + 38., Model.GetLocation().Z + .54 * Car.Dimensions.Z);
            Blow.Normal = Out;
            Blow.Motion = ContactVelocity(Car.Road, Hit.ImpactPoint - Car.GetActorLocation());
            Blow.Closing = Into; Blow.Slide = Along;
            Blow.Zone = FMath::Abs(Way.X) > FMath::Abs(Way.Y) ? (Way.X < 0. ? Front : Rear) : (Way.Y > 0. ? Left : Right);
            Blow.Fresh = Is.X - Was.X; Blow.Glass = Is.Y - Was.Y;
            Blow.Paint = PaintOf(Car.Body);
            Blow.Car = &Car; Blow.Struck = Against;
            Fx->Blow(Blow);
            const bool bMidEngine = Car.ModelId == TEXT("Scythe") || Car.ModelId == TEXT("VantaGT");
            Fx->Hurt(Car, Car.ModelRoot, Car.Dimensions, Car.DamageZones[Front].Crush, Car.DamageZones[bMidEngine ? Rear : Front].Crush, bMidEngine);
        };
        if (bHere) Show(*this, N, Closing * Share, Tangential * ObstacleRetention, WornHere, Hit.GetActor());
        if (bThere) Show(*Other, -N, Closing * (1.f-Share), Tangential, WornThere, this);
        // One dent in a third of a second is enough for the damage, but sparks fly for as long as the flank grinds along.
        if (Tangential > 240.f && Tangential > .8f * Closing && ModelRoot && ObstacleRetention > .6f)
            Fx->Scrape(ModelRoot, Hit.ImpactPoint, N, FVector::VectorPlaneProject(ContactVelocity(Road, Hit.ImpactPoint - GetActorLocation()), N), PaintOf(Body));
    }
    // His own crash, from thirty kilometres an hour on, is worth a film.
    if (bAccepted && Closing > 830.f && (IsPlayerControlled() || (Other && Other->IsPlayerControlled())))
    {
        PalmClips::Mark(TEXT("crash"));
        if (UPalmReact* const React = UPalmReact::Of(GetWorld())) React->Happened(Hit.ImpactPoint, TEXT("crash"));
    }
    if (bAccepted)
        if (auto* Feedback = GetWorld()->GetSubsystem<UPalmImpactFeedback>())
            Feedback->CarImpact(Hit.ImpactPoint, N, Closing * ObstacleRetention, Tangential * ObstacleRetention,
                                bBrokenHere || bBrokenThere, GetController() ? GetController() : Other ? Other->GetController() : nullptr);
}

bool APalmVehicle::DeformAt(const FVector& WorldPoint, const FVector& Inward, float Closing, float Tangential,
                            AActor* Obstacle, bool& bBrokeGlass, bool bPointDamage)
{
    if (Kind != EPalmVehicleKind::Car || !GetWorld() || !ModelRoot) return false;
    const float Scrape = Tangential > 420.f && Closing > 35.f ? FMath::Clamp((Tangential-420.f)/3600.f, 0.f, .11f) : 0.f;
    const float KineticJoules = .5f * Road.MassKg * FMath::Square(Closing * .01f);
    const float Permanent = FMath::Clamp((KineticJoules / Road.MassKg - 2.5f) / 246.f, 0.f, .96f);
    if (FMath::Max(Permanent, Scrape) < .008f) return false;

    const FTransform& Model = ModelRoot->GetComponentTransform();
    FVector Point = Model.InverseTransformPosition(WorldPoint);
    FVector Direction = Model.InverseTransformVectorNoScale(Inward).GetSafeNormal2D();
    if (Direction.IsNearlyZero()) Direction = (-Point).GetSafeNormal2D();
    if (Direction.IsNearlyZero()) Direction = -FVector::ForwardVector;
    const int32 Index = FMath::Abs(Direction.X) > FMath::Abs(Direction.Y)
        ? (Direction.X < 0 ? Front : Rear) : (Direction.Y > 0 ? Left : Right);
    FDamageZone& Zone = DamageZones[Index];
    const double Now = GetWorld()->GetTimeSeconds();
    if (!bPointDamage && Zone.LastObstacle == Obstacle && Now - Zone.LastContact < .32) return false;
    Zone.LastObstacle = Obstacle;
    Zone.LastContact = Now;
    if (!bPointDamage)
    {
        Point.X = FMath::Clamp(Point.X, -.49*Dimensions.X, .49*Dimensions.X);
        Point.Y = FMath::Clamp(Point.Y, -.46*Dimensions.Y, .46*Dimensions.Y);
        if (Index < 2) Point.X = (Index == Front ? .47 : -.47)*Dimensions.X;
        else Point.Y = (Index == Left ? -.47 : .47)*Dimensions.Y;
        Point.Z = FMath::Clamp(Point.Z, .24*Dimensions.Z, .55*Dimensions.Z);
    }
    const float Dose = FMath::Max(Permanent, Scrape);
    const float Previous = Zone.Crush;
    const float Blend = Dose / FMath::Max(.001f, Previous + Dose);
    Zone.Point = FMath::Lerp(Zone.Point, Point, Blend);
    Zone.Inward = FMath::Lerp(Zone.Inward, Direction, Blend).GetSafeNormal();
    Zone.Crush = FMath::Min(1.f, Previous + Dose*(1.f-.65f*Previous));
    const float OldGlass = Zone.Glazing;
    const bool AtGlassHeight = Point.Z > Dimensions.Z*.52;
    const float GlassDose = bPointDamage && AtGlassHeight ? FMath::Clamp(Dose*1.9f,.10f,.85f) :
        FMath::Clamp((Closing - (Index < 2 ? 820.f : 680.f)) / 1150.f, 0.f, .90f);
    Zone.Glazing = FMath::Min(1.f, OldGlass + GlassDose*(1.f-OldGlass*.55f));
    bBrokeGlass = OldGlass < .28f && Zone.Glazing >= .28f;

    for (FRoadWheel& Wheel : RoadWheels)
    {
        const float Reach = FMath::Clamp(float(Dimensions.Y*.84), 112.f, 195.f);
        const float Proximity = FMath::Clamp(1.f-float(FVector::Dist2D(Point, Wheel.Rest))/Reach, 0.f, 1.f);
        Wheel.Damage = FMath::Min(1.f, Wheel.Damage + FMath::Max(0.f,Permanent-.08f)*Proximity*1.65f);
    }
    Road.MotorAcceleration = BaseMotorAcceleration * GetPowerFactor();
    Road.TyreGrip = BaseTyreGrip * (1.f-.38f*GetWheelDamage());
    UpdateDamageMaterials();
    UE_LOG(LogTemp, Display, TEXT("PALM_CAR_DAMAGE model=%s zone=%d normal=%.0f body=%.3f glass=%.3f wheel=%.3f power=%.3f materials=%d"),
        *ModelId,Index,Closing,Zone.Crush,Zone.Glazing,GetWheelDamage(),GetPowerFactor(),bDamageMaterialsReady);
    return true;
}

float APalmVehicle::TakeDamage(float Amount, const FDamageEvent& Event, AController* InstigatorController, AActor* Causer)
{
    const float Applied = Super::TakeDamage(Amount,Event,InstigatorController,Causer);
    if (Applied <= 0.f || Kind != EPalmVehicleKind::Car ||
        (!Event.IsOfType(FPointDamageEvent::ClassID) && !Event.IsOfType(FRadialDamageEvent::ClassID))) return Applied;
    FHitResult Hit;
    FVector Impulse;
    Event.GetBestHitInfo(this,Causer,Hit,Impulse);
    const FVector Inward = Hit.ImpactNormal.IsNearlyZero() ? Impulse.GetSafeNormal() : -Hit.ImpactNormal;
    bool Glass = false;
    float Force = FMath::Clamp(FMath::Sqrt(Applied)*95.f, 220.f, 1800.f);
    // A blast beside a car used to leave it a scratch. How much of it the car has got: nothing from six metres on, all of it within three.
    UPalmCrashFx* const Fx = Event.IsOfType(FRadialDamageEvent::ClassID) && ModelRoot ? UPalmCrashFx::In(this) : nullptr;
    const float Caught = Fx ? FMath::Clamp((Applied - 24.f) / 120.f, 0.f, 1.f) : 0.f;
    if (Caught > 0.f) Force = FMath::Max(Force, FMath::Lerp(520.f, 1680.f, Caught));
    DeformAt(Hit.ImpactPoint, Inward, Force, 0.f, Causer, Glass, true);
    if (Caught <= 0.f) return Applied;

    // The windows go on all sides, and the paint chars.
    for (int32 I = 0; I < 4; ++I)
    {
        FDamageZone& Zone = DamageZones[I];
        if (Zone.Crush < .06f)
        {
            Zone.Point = I < 2 ? FVector(Dimensions.X*(I == Front ? .2 : -.27), 0., Dimensions.Z*.72)
                               : FVector(Dimensions.X*-.04, Dimensions.Y*(I == Left ? -.42 : .42), Dimensions.Z*.72);
            Zone.Inward = I < 2 ? FVector(I == Front ? -1. : 1., 0., 0.) : FVector(0., I == Left ? 1. : -1., 0.);
            Zone.Crush = FMath::Max(Zone.Crush, .05f * Caught);
        }
        Zone.Glazing = FMath::Max(Zone.Glazing, .5f + .5f * Caught);
    }
    UpdateDamageMaterials();
    const FLinearColor Paint = PaintOf(Body);
    TArray<UStaticMeshComponent*, TInlineAllocator<8>> Pieces = {Body.Get(),LeftDoor.Get(),RightDoor.Get()};
    for (UStaticMeshComponent* Extra : Extras) Pieces.Add(Extra);
    for (UStaticMeshComponent* Piece : Pieces) if (Piece) Fx->Char(*this, *Piece, .3f + .62f * Caught);
    const bool bEmpty = !Driver && !IsBoarding() && !IsInTraffic() && !bPatrolUnit;
    if (bEmpty && Caught > .5f)
    {
        const bool bFromLeft = ModelRoot->GetComponentTransform().InverseTransformPosition(Hit.ImpactPoint).Y < 0.;
        SetDoorOpening(-1.f, bFromLeft ? .1f : .16f + .3f * Caught);
        SetDoorOpening(1.f, bFromLeft ? .16f + .3f * Caught : .1f);
    }
    Fx->Blasted(this, ModelRoot, Dimensions, static_cast<const FRadialDamageEvent&>(Event).Origin, Caught, Paint, bEmpty);
    const bool bMidEngine = ModelId == TEXT("Scythe") || ModelId == TEXT("VantaGT");
    Fx->Hurt(*this, ModelRoot, Dimensions, DamageZones[Front].Crush, FMath::Max(DamageZones[bMidEngine ? Rear : Front].Crush, .55f + .35f * Caught), bMidEngine);
    return Applied;
}

void APalmVehicle::UpdateDamageMaterials()
{
    const bool bInstall = !bDamageMaterialsReady;
    if (!DamagedBodyMaterial || !DamagedGlassMaterial) return;
    static const FName Centres[] = {TEXT("CrashC0"),TEXT("CrashC1"),TEXT("CrashC2"),TEXT("CrashC3")};
    static const FName Pushes[] = {TEXT("CrashD0"),TEXT("CrashD1"),TEXT("CrashD2"),TEXT("CrashD3")};

    TArray<UStaticMeshComponent*, TInlineAllocator<8>> Pieces = {Body.Get(),LeftDoor.Get(),RightDoor.Get()};
    for (UStaticMeshComponent* Extra : Extras) Pieces.Add(Extra);
    int32 Waiting = 0;
    for (UStaticMeshComponent* Piece : Pieces)
    {
        if (!Piece) continue;

        const FTransform Bind(FRotator(0,180,0), Piece->GetRelativeLocation());
        TMap<UMaterialInterface*, UMaterialInstanceDynamic*> Reuse;
        for (int32 Slot=0; Slot<Piece->GetNumMaterials(); ++Slot)
        {
            UMaterialInterface* Original = Piece->GetMaterial(Slot);
            if (!Original || !Original->GetMaterial()) continue;
            bool bGlass = false;
            UMaterialInstanceDynamic* MID = nullptr;
            if (PackRow)
            {

                MID = Cast<UMaterialInstanceDynamic>(Original);
                if (!MID)
                {
                    FLinearColor Unused;
                    if (!bInstall || !Original->GetVectorParameterValue(FHashedMaterialParameterInfo(Centres[0]),Unused)) continue;
                    if (auto* Found = Reuse.Find(Original)) MID = *Found;
                    else
                    {
                        MID = UMaterialInstanceDynamic::Create(Original, Piece);
                        Reuse.Add(Original, MID);
                    }
                    PutOnSkin(*Piece, Slot, MID);
                }
                bGlass = IsTranslucentBlendMode(MID->GetBlendMode());
            }
            else if (bInstall)
            {
                const FName Master = Original->GetMaterial()->GetFName();
                bGlass = Master == TEXT("M_VehicleGlass");
                if (!bGlass && Master != TEXT("M_VehicleSurface")) continue;
                if (auto* Found = Reuse.Find(Original)) MID = *Found;
                else
                {
                    MID = UMaterialInstanceDynamic::Create(bGlass ? DamagedGlassMaterial.Get() : DamagedBodyMaterial.Get(), Piece);
                    MID->CopyMaterialUniformParameters(Original);
                    Reuse.Add(Original, MID);
                }
                PutOnSkin(*Piece, Slot, MID);
            }
            else
            {
                MID = Cast<UMaterialInstanceDynamic>(Original);
                if (!MID) continue;
                const FName Master = MID->GetMaterial()->GetFName();
                bGlass = Master == TEXT("M_PalmCrashGlass");
                if (!bGlass && Master != TEXT("M_PalmCrashBody")) continue;
            }
            for (int32 I=0; I<4; ++I)
            {
                const FDamageZone& Zone = DamageZones[I];
                FVector Centre = Zone.Point;
                const float Level = bGlass ? Zone.Glazing : Zone.Crush;
                float Radius = FMath::Clamp(float(Dimensions.Y)*(.33f+.62f*FMath::Sqrt(Zone.Crush)),36.f,205.f);

                if (bGlass && !PackRow)
                {
                    Centre.Z = Dimensions.Z*.66;
                    if (I<2) Centre.X = Dimensions.X*(I==Front ? .16 : -.235);
                    else Centre.Y = Dimensions.Y*(I==Left ? -.405 : .405);
                    Radius = FMath::Clamp(float(Dimensions.Y)*(.41f+.38f*Level),45.f,170.f);
                }
                FVector Offset = Zone.Inward * (Zone.Crush*FMath::Clamp(float(Dimensions.X)*.115f,28.f,65.f));
                if (I<2) Offset.Z += Zone.Crush*(I==Front ? 7.f : 4.f);
                if (bGlass && !PackRow) Offset *= .20f;
                const FVector LocalCentre = Bind.InverseTransformPosition(Centre);
                const FVector LocalOffset = Bind.InverseTransformVectorNoScale(Offset);
                MID->SetVectorParameterValue(Centres[I],FLinearColor(LocalCentre.X,LocalCentre.Y,LocalCentre.Z,Radius));
                MID->SetVectorParameterValue(Pushes[I],FLinearColor(LocalOffset.X,LocalOffset.Y,LocalOffset.Z,Level));
            }
        }
        if (bInstall && GCarSkin)
        {
            // The piece is drawn as it was until the engine has the pipelines, and then the engine itself makes it anew.
            Piece->bEvaluateWorldPositionOffset = true;
            Piece->bEvaluateWorldPositionOffsetInRayTracing = true;
            Piece->PrecachePSOs();
            if (Piece->IsPSOPrecaching()) ++Waiting;
            else Piece->MarkRenderStateDirty();
        }
        else if (bInstall)
        {
            Piece->SetEvaluateWorldPositionOffset(true);
            Piece->SetEvaluateWorldPositionOffsetInRayTracing(true);
        }
    }
    if (bInstall) UE_LOG(LogTemp, Display, TEXT("PALM_CAR_SKIN model=%s on=%d pieces=%d waiting=%d"), *ModelId, GCarSkin, Pieces.Num(), Waiting);
    bDamageMaterialsReady = true;
}
