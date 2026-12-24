#include "PalmVehicle.h"
#include "PalmClips.h"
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
void Wear(UStaticMeshComponent& Piece, int32 Slot, UMaterialInstanceDynamic* Skin)
{
    if (!GCarSkin)
    {
        Piece.SetMaterial(Slot, Skin);
        return;
    }
    if (Piece.OverrideMaterials.Num() <= Slot) Piece.OverrideMaterials.SetNumZeroed(Slot + 1);
    Piece.OverrideMaterials[Slot] = Skin;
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

    const float Share = Other ? Other->Road.MassKg / (Other->Road.MassKg + Road.MassKg) : ObstacleRetention;
    bool bBrokenHere = false, bBrokenThere = false;
    bool bAccepted = DeformAt(Hit.ImpactPoint, N, Closing * Share, Tangential * ObstacleRetention,
                              Hit.GetActor(), bBrokenHere);
    if (Other) bAccepted |= Other->DeformAt(Hit.ImpactPoint, -N, Closing * (1.f-Share), Tangential,
                                           this, bBrokenThere);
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
    DeformAt(Hit.ImpactPoint, Inward, FMath::Clamp(FMath::Sqrt(Applied)*95.f, 220.f, 1800.f), 0.f, Causer, Glass, true);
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
                    Wear(*Piece, Slot, MID);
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
                Wear(*Piece, Slot, MID);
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
