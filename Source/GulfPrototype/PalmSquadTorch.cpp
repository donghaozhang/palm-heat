// In the dark each of them has a lamp, at his gun while it is up and at his shoulder while it hangs: one sees from afar where they search, and it shows what is before them.
// Four at the most, without shadows. Each reaches only as far as the first wall on its way, or it would shine through it; the beam in the air ends there as well.
#include "PalmSquad.h"
#include "PalmCityState.h"
#include "PalmPed.h"
#include "PalmPoliceBeam.h"
#include "PalmPoliceFire.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
TAutoConsoleVariable<int32> CVarSquadTorch(TEXT("palm.Squad.Torch"), 1, TEXT("0: the police have no lamps in the dark (as before). 1: they have, four of them at the most"));
TAutoConsoleVariable<float> CVarSquadTorchGlow(TEXT("palm.Squad.Torch.Glow"), 1.f, TEXT("Times how bright the lamps of the police are"));
TAutoConsoleVariable<float> CVarSquadTorchBeam(TEXT("palm.Squad.Torch.Beam"), 1.f, TEXT("Times how bright the beams of these lamps are in the air. 0: one sees only where they end (as before)"));
TAutoConsoleVariable<int32> CVarSquadTorchNear(TEXT("palm.Squad.Torch.Near"), 1, TEXT("0: such a lamp is as bright a step from a wall or from a man as it is down the street, and there is nothing but white there (as before). 1: near something it is dimmer"));

constexpr int32 MostTorches = 4;
constexpr double SeenFrom = 7000., Throws = 1700.;
constexpr float TorchCandela = 260.f, TorchLux = 5.f, TorchInner = 6.f, TorchOuter = 18.f;      // Lux: so bright at the most on whatever it falls on. With nine a pale wall two steps away was a white disc with a hard rim

struct FTorch
{
    TWeakObjectPtr<APalmPed> Man;
    FVector Way = FVector::ZeroVector;
    double Free = Throws, Reach = Throws;       // to the first thing in its way, and how far it shines for that
    double Near = Throws;                       // to that thing, or to whoever stands in its light before it
    float Share = 0.f, Power = 0.f, Glass = -1.f;       // Glass: how bright its own was set last
    bool bLooked = false, bGoes = false;
};

struct FTorches
{
    TWeakObjectPtr<UWorld> World;
    TWeakObjectPtr<AActor> Holder;
    TWeakObjectPtr<USpotLightComponent> Lights[MostTorches];
    TWeakObjectPtr<UStaticMeshComponent> Cards[MostTorches];
    TWeakObjectPtr<UMaterialInstanceDynamic> Glows[MostTorches];
    FPalmPoliceShaft Shafts[MostTorches];
    FTorch Each[MostTorches];
    double SwapAt = 0.;
    int32 Turn = 0;
    bool bShown = false, bNone = false;
} Torch;

bool Prepare(UWorld& World)
{
    if (Torch.World.Get() != &World) { Torch = FTorches(); Torch.World = &World; }
    if (Torch.Holder.IsValid()) return true;
    if (Torch.bNone) return false;
    UStaticMesh* const Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    UMaterialInterface* const Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/BlastFx/Materials/M_PalmGlow.M_PalmGlow"));
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AActor* const Holder = World.SpawnActor<AActor>(Params);
    if (!Holder) { Torch.bNone = true; return false; }
    USceneComponent* const Root = NewObject<USceneComponent>(Holder, NAME_None, RF_Transient);
    Root->SetMobility(EComponentMobility::Movable);
    Holder->SetRootComponent(Root);
    Root->RegisterComponent();
    for (int32 I = 0; I < MostTorches; ++I)
    {
        USpotLightComponent* const Light = NewObject<USpotLightComponent>(Holder, NAME_None, RF_Transient);
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetIntensityUnits(ELightUnits::Candelas);
        Light->SetUseInverseSquaredFalloff(true);
        Light->SetIntensity(TorchCandela);
        Light->SetLightColor(FLinearColor(.86f, .93f, 1.f));
        Light->SetInnerConeAngle(TorchInner);
        Light->SetOuterConeAngle(TorchOuter);
        Light->SetAttenuationRadius(float(Throws));
        Light->SetCastShadows(false);
        Light->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
        Light->SetVolumetricScatteringIntensity(0.f);
        Light->SetIndirectLightingIntensity(0.f);
        Light->SetAffectTranslucentLighting(false);
        Light->SetSpecularScale(.004f);        // with twenty times this a wet pavement had a white balloon on it
        Light->SetVisibility(false);
        Light->SetupAttachment(Root);
        Light->RegisterComponent();
        Torch.Lights[I] = Light;
        Torch.Shafts[I].Make(*Holder, 170.f);
        if (!Plane || !Glow) continue;
        // The glass of the lamp, for whoever looks into it.
        UStaticMeshComponent* const Card = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
        UMaterialInstanceDynamic* const Own = UMaterialInstanceDynamic::Create(Glow, Card);
        Own->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.86f, .94f, 1.f));
        Card->SetMobility(EComponentMobility::Movable);
        Card->SetStaticMesh(Plane);
        Card->SetMaterial(0, Own);
        Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Card->SetGenerateOverlapEvents(false);
        Card->SetCanEverAffectNavigation(false);
        Card->SetCastShadow(false);
        Card->bAffectDistanceFieldLighting = false;
        Card->bAffectDynamicIndirectLighting = false;
        Card->SetVisibleInRayTracing(false);
        Card->SetVisibility(false);
        Card->SetupAttachment(Root);
        Card->RegisterComponent();
        Torch.Cards[I] = Card;
        Torch.Glows[I] = Own;
    }
    Torch.Holder = Holder;
    PalmCity::Did(TEXT("police torches"));
    return true;
}

void Darken(int32 I)
{
    if (USpotLightComponent* const Light = Torch.Lights[I].Get()) Light->SetVisibility(false);
    if (UStaticMeshComponent* const Card = Torch.Cards[I].Get()) Card->SetVisibility(false);
    Torch.Shafts[I].Hide();
    Torch.Each[I] = FTorch();
}
}

bool UPalmSquad::TorchOn() { return IsOn() && CVarSquadTorch.GetValueOnGameThread() != 0; }

// Where his lamp is and which way it shines. False: it is out.
bool UPalmSquad::Shines(const APalmPed& P, FVector& At, FVector& Way) const
{
    if (!P.IsAvailable() || P.IsHidden()) return false;
    const FMan* const M = Men.FindByPredicate([&P](const FMan& Each) { return Each.Ped.Get() == &P; });
    const FRest* const R = M ? nullptr : Rests.FindByPredicate([&P](const FRest& Each) { return Each.Ped.Get() == &P; });
    if ((!M && !R) || (R && R->bGoes)) return false;
    const bool bKneels = M && M->bKneels;
    // Down behind something, or running for his life, nobody keeps it lit.
    if (M && (M->bShy || M->Duty == EPalmDuty::Duck || M->Duty == EPalmDuty::Flee || (P.IsCrouched() && !bKneels))) return false;
    const double Now = GetWorld()->GetTimeSeconds(), Hand = P.GetRosterIndex();
    const FVector Here = P.GetActorLocation();
    double Yaw = P.GetActorRotation().Yaw, Pitch = -9.;
    if (M && !M->bLow && !bKneels && FPalmPoliceFire::Muzzle(P, At))
    {
        const double Feet = Here.Z - P.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        const bool bSearches = M->Duty == EPalmDuty::Search;
        const FVector To = bSearches ? FVector(M->LooksAt.X, M->LooksAt.Y, FMath::Min(M->LooksAt.Z, Feet + 60.)) : Him + FVector(0., 0., 10.);
        Pitch = -FMath::RadiansToDegrees(FMath::Atan2(At.Z - To.Z, FMath::Max(FVector::Dist2D(At, To), 200.)));
    }
    else
    {
        const FVector Ahead = P.GetActorForwardVector().GetSafeNormal2D(), Left(Ahead.Y, -Ahead.X, 0.);
        At = Here + Ahead * (bKneels ? 38. : 21.) + Left * 13. + FVector(0., 0., bKneels ? 8. : 40.);
        Yaw += .75 * FPalmPoliceFire::HeadTurn(P);
        Pitch += .6 * FPalmPoliceFire::HeadTilt(P);
        if (bKneels) Pitch = -7.;
    }
    Way = FRotator(Pitch + .9 * FMath::Sin(Now * 2.3 + Hand), Yaw + 1.2 * FMath::Sin(Now * 1.7 + Hand * 2.), 0.).Vector();
    return true;
}

void UPalmSquad::Torches(float DeltaSeconds)
{
    UWorld* const World = GetWorld();
    const bool bOurs = World && Torch.World.Get() == World;
    const float Dark = (Men.IsEmpty() && Rests.IsEmpty()) || !TorchOn() ? 0.f : FMath::Clamp((PalmCity::Dark(World) - .3f) / .4f, 0.f, 1.f);
    const APlayerController* const PC = World ? World->GetFirstPlayerController() : nullptr;
    if (Dark <= 0.f || !PC || !PC->PlayerCameraManager || !Prepare(*World))
    {
        if (!bOurs || !Torch.bShown) return;
        for (int32 I = 0; I < MostTorches; ++I) Darken(I);
        Torch.bShown = false;
        return;
    }
    const FVector Camera = PC->PlayerCameraManager->GetCameraLocation();
    const double Now = World->GetTimeSeconds();
    FVector At, Way;

    // The nearest four that are lit; whoever has one keeps it unless another one is much nearer.
    TArray<APalmPed*, TInlineAllocator<12>> Wait;
    for (const FMan& M : Men) if (APalmPed* const P = M.Ped.Get()) Wait.Add(P);
    for (const FRest& R : Rests) if (APalmPed* const P = R.Ped.Get()) Wait.AddUnique(P);
    for (const FTorch& T : Torch.Each) Wait.RemoveSwap(T.Man.Get());
    const auto Away = [&Camera](const APalmPed& P) { return FVector::DistSquared(P.GetActorLocation(), Camera); };
    Wait.RemoveAllSwap([&](const APalmPed* P) { return Away(*P) > FMath::Square(SeenFrom) || !Shines(*P, At, Way); });
    Wait.Sort([&](const APalmPed& A, const APalmPed& B) { return Away(A) < Away(B); });
    for (int32 I = 0; I < MostTorches && !Wait.IsEmpty(); ++I)
    {
        FTorch& T = Torch.Each[I];
        if (T.Man.IsValid()) continue;
        T = FTorch();
        T.Man = Wait[0];
        Wait.RemoveAt(0);
        if (!Torch.bShown) UE_LOG(LogTemp, Display, TEXT("PALM_SQUAD torches men=%d dark=%.2f t=%.2f"), Men.Num(), Dark, Now);
        Torch.bShown = true;
    }
    if (!Wait.IsEmpty() && (Now > Torch.SwapAt || Now < Torch.SwapAt - 2.))
    {
        Torch.SwapAt = Now + .5;
        FTorch* Last = nullptr;
        for (FTorch& T : Torch.Each) if (T.Man.IsValid() && !T.bGoes && (!Last || Away(*T.Man) > Away(*Last->Man))) Last = &T;
        if (Last && Away(*Last->Man) > 1.7 * Away(*Wait[0])) Last->bGoes = true;
    }

    Torch.Turn = (Torch.Turn + 1) % MostTorches;
    const float Gain = Dark * FMath::Max(CVarSquadTorchGlow.GetValueOnGameThread(), 0.f), Beams = FMath::Max(CVarSquadTorchBeam.GetValueOnGameThread(), 0.f);
    const bool bDims = CVarSquadTorchNear.GetValueOnGameThread() != 0;
    for (int32 I = 0; I < MostTorches; ++I)
    {
        FTorch& T = Torch.Each[I];
        const APalmPed* const P = T.Man.Get();
        USpotLightComponent* const Light = Torch.Lights[I].Get();
        const bool bLit = P && Light && !T.bGoes && Shines(*P, At, Way);
        T.Share = FMath::FInterpConstantTo(T.Share, bLit ? 1.f : 0.f, DeltaSeconds, bLit ? 5.f : 9.f);
        if (!bLit)
        {
            Torch.Shafts[I].Hide();
            if (T.Share <= 0.f || !P || !Light) { if (Light && Light->IsVisible()) Darken(I); else T = FTorch(); }
            else Light->SetIntensity((bDims && T.Power > 0.f ? T.Power : TorchCandela) * Gain * T.Share);
            continue;
        }
        T.Way = T.Way.IsNearlyZero() ? Way : FMath::VInterpTo(T.Way, Way, DeltaSeconds, 11.f).GetSafeNormal();
        if (I == Torch.Turn || !T.bLooked)
        {
            T.bLooked = true;
            FCollisionObjectQueryParams Things(ECC_WorldStatic);
            Things.AddObjectTypesToQuery(ECC_Vehicle);
            const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmSquadTorch), false, P);
            FHitResult Hit;
            const bool bHit = World->LineTraceSingleByObjectType(Hit, At, At + T.Way * Throws, Things, Query) && !Hit.bStartPenetrating;
            T.Free = T.Near = bHit ? FMath::Max(double(Hit.Distance), 60.) : Throws;
            if (bDims && World->LineTraceSingleByObjectType(Hit, At, At + T.Way * FMath::Min(T.Free, 400.), FCollisionObjectQueryParams(ECC_Pawn), Query)) T.Near = FMath::Max(double(Hit.Distance), 60.);
        }
        // As bright on the wall as if it went on, and nothing behind it.
        const double Want = FMath::Min(T.Free * 1.12 + 170., Throws);
        T.Reach = Want < T.Reach ? Want : FMath::FInterpTo(T.Reach, Want, double(DeltaSeconds), 9.);
        const double Fades = FMath::Square(1. - FMath::Pow(FMath::Min(T.Free / T.Reach, 1.), 4.));
        const double Off = FVector::Dist(Camera, At);
        const float On = T.Share * Gain * float(1. - FMath::SmoothStep(.8, 1., Off / SeenFrom));
        Light->SetAttenuationRadius(float(T.Reach));
        double Power = TorchCandela * FMath::Clamp(1. / FMath::Max(Fades, .05), 1., 2.6);
        if (bDims)
        {
            // How far he is, in every frame: the lamp looks only in one of four, and he who steps out in front of it would be white until then.
            double Ends = T.Near;
            if (const APawn* const Pawn = PC->GetPawn())
            {
                const FVector To = Pawn->GetActorLocation() - At;
                if (const double Long = To.Size(); Long < Ends && (To | T.Way) > .96 * Long) Ends = FMath::Max(Long, 60.);
            }
            Power = FMath::Min(Power, TorchLux * FMath::Square(Ends * .01) / FMath::Max(FMath::Square(1. - FMath::Pow(FMath::Min(Ends / T.Reach, 1.), 4.)), .05));
            // There are up to four of them, and all on him as soon as they have found him.
            Power *= FPalmPoliceGlare::Share(&T, At, T.Way, At + T.Way * Ends, Power * On, T.Reach, TorchInner, TorchOuter, .3f);
        }
        T.Power = bDims && T.Power > 0.f && Power > T.Power ? FMath::FInterpTo(T.Power, float(Power), DeltaSeconds, 8.f) : float(Power);     // dimmer at once, brighter by and by
        Light->SetIntensity(T.Power * On);
        Light->SetWorldLocationAndRotation(At + T.Way * 6., T.Way.Rotation());
        if (!Light->IsVisible()) Light->SetVisibility(true);
        if (Beams > 0.f) Torch.Shafts[I].Show(*World, Camera, At + T.Way * 10., T.Way, T.Free * 1.02, T.Free * .125, On * Beams * .11f);
        else Torch.Shafts[I].Hide();

        UStaticMeshComponent* const Card = Torch.Cards[I].Get();
        UMaterialInstanceDynamic* const Own = Torch.Glows[I].Get();
        if (!Card || !Own) continue;
        const FVector Eye = (Camera - At).GetSafeNormal();
        const double Facing = Eye | T.Way;
        // Drawn larger from afar or there would be nothing left of it, and as much dimmer: as bright as from near, its bloom hides the whole man.
        const double Grows = FMath::Clamp(Off / 1800., 1., Beams > 0.f ? 1.7 : 2.2);
        const float Blinds = FMath::Pow(float(FMath::Clamp(Facing, 0., 1.)), 6.f), Glass = On * FMath::Lerp(.2f, 1.f, Blinds) * float(FMath::Clamp((Facing + .2) * 4., 0., 1.) / (Beams > 0.f ? Grows : 1.));
        const bool bGlass = Glass > .004f;
        if (Card->IsVisible() != bGlass) Card->SetVisibility(bGlass);
        if (!bGlass) continue;
        // Smaller than a head even from the front, or he has a white ball for a face. The bloom of the picture makes it wide enough.
        const double Size = FMath::Lerp(6., 15., double(Blinds)) * Grows;
        if (FMath::Abs(Glass - T.Glass) > .02f + .06f * Glass) { T.Glass = Glass; Own->SetScalarParameterValue(TEXT("Glow"), Glass); }      // not every frame
        Card->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(Eye).ToQuat(), At + T.Way * 8., FVector(Size / 100.)));
    }
}
