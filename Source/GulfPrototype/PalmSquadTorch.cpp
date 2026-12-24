// In the dark each of them has a lamp at his gun: one sees from afar where they search, and it blinds whoever they have found. No real light, that is what the
// night has too many of already: a glare at the barrel, a faint beam, and a bright patch where it falls.
#include "PalmSquad.h"
#include "PalmCityState.h"
#include "PalmPed.h"
#include "PalmPoliceFire.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
TAutoConsoleVariable<int32> CVarSquadTorch(TEXT("palm.Squad.Torch"), 0, TEXT("0: the police have no lamps at their guns in the dark (as before). 1: they have"));
TAutoConsoleVariable<float> CVarSquadTorchGlow(TEXT("palm.Squad.Torch.Glow"), 1.f, TEXT("Times how bright the lamps at the guns of the police are"));
TAutoConsoleVariable<float> CVarSquadTorchBeam(TEXT("palm.Squad.Torch.Beam"), 0.f, TEXT("Times how bright the beam in the air is. It is a soft blot drawn long and looks like a wisp of fog beside the gun, so there is none"));

constexpr int32 MostTorches = 4, Glare = 0, Beam = 1, Patch = 2, Parts = 3;
constexpr double SeenFrom = 7000., BeamLong = 420., Throws = 1800.;

struct FTorch
{
    TWeakObjectPtr<APalmPed> Man;
    FVector Way = FVector::ZeroVector, Falls = FVector::ZeroVector, Normal = FVector::UpVector;
    float Share = 0.f;
    bool bFalls = false;
};

struct FTorches
{
    TWeakObjectPtr<UWorld> World;
    TWeakObjectPtr<AActor> Holder;
    TWeakObjectPtr<UStaticMeshComponent> Cards[MostTorches * Parts];
    TWeakObjectPtr<UMaterialInstanceDynamic> Glows[MostTorches * Parts];
    FTorch Each[MostTorches];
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
    AActor* const Holder = Plane && Glow ? World.SpawnActor<AActor>(Params) : nullptr;
    if (!Holder) { Torch.bNone = true; return false; }
    USceneComponent* const Root = NewObject<USceneComponent>(Holder, NAME_None, RF_Transient);
    Root->SetMobility(EComponentMobility::Movable);
    Holder->SetRootComponent(Root);
    Root->RegisterComponent();
    for (int32 I = 0; I < MostTorches * Parts; ++I)
    {
        UStaticMeshComponent* const Card = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
        UMaterialInstanceDynamic* const Own = UMaterialInstanceDynamic::Create(Glow, Card);
        Own->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.86f, .94f, 1.f) * (I % Parts == Glare ? 1.f : 8.f));        // much tint and little glow, or its heart is a white spot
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

void Show(int32 I, float Glow, const FTransform& Where)
{
    UStaticMeshComponent* const Card = Torch.Cards[I].Get();
    UMaterialInstanceDynamic* const Own = Torch.Glows[I].Get();
    if (!Card || !Own) return;
    Card->SetVisibility(Glow > .001f);
    if (Glow <= .001f) return;
    Own->SetScalarParameterValue(TEXT("Glow"), Glow);
    Card->SetWorldTransform(Where);
}
}

void UPalmSquad::Torches(float DeltaSeconds)
{
    UWorld* const World = GetWorld();
    const bool bOurs = World && Torch.World.Get() == World;
    const float Dark = Men.IsEmpty() || CVarSquadTorch.GetValueOnGameThread() == 0 ? 0.f : FMath::Clamp((PalmCity::Dark(World) - .3f) / .4f, 0.f, 1.f);
    const APlayerController* const PC = World ? World->GetFirstPlayerController() : nullptr;
    if (Dark <= 0.f || !PC || !PC->PlayerCameraManager || !Prepare(*World))
    {
        if (!bOurs || !Torch.bShown) return;
        for (const TWeakObjectPtr<UStaticMeshComponent>& Card : Torch.Cards) if (Card.IsValid()) Card->SetVisibility(false);
        for (FTorch& T : Torch.Each) T = FTorch();
        Torch.bShown = false;
        return;
    }
    const FVector Camera = PC->PlayerCameraManager->GetCameraLocation();
    // Down behind something, or running for his life, nobody keeps it lit.
    const auto Lit = [&Camera](const FMan& M, FVector& At)
    {
        const APalmPed* const P = M.Ped.Get();
        return P && P->IsAvailable() && !P->IsHidden() && !P->IsCrouched() && !M.bShy && M.Duty != EPalmDuty::Duck && M.Duty != EPalmDuty::Flee
            && FVector::DistSquared(P->GetActorLocation(), Camera) < FMath::Square(SeenFrom) && FPalmPoliceFire::Muzzle(*P, At);
    };

    FVector At;
    for (FTorch& Free : Torch.Each)
    {
        if (Free.Man.IsValid()) continue;
        const FMan* Best = nullptr;
        double Least = MAX_dbl;
        for (const FMan& M : Men)
        {
            bool bHas = false;
            for (const FTorch& T : Torch.Each) bHas |= T.Man == M.Ped;
            if (bHas || !Lit(M, At)) continue;
            if (const double Away = FVector::DistSquared(At, Camera); Away < Least) { Least = Away; Best = &M; }
        }
        if (!Best) break;
        Free = FTorch();
        Free.Man = Best->Ped;
        if (!Torch.bShown) UE_LOG(LogTemp, Display, TEXT("PALM_SQUAD torches men=%d dark=%.2f t=%.2f"), Men.Num(), Dark, World->GetTimeSeconds());
        Torch.bShown = true;
    }

    Torch.Turn = (Torch.Turn + 1) % MostTorches;
    const float Gain = Dark * FMath::Max(CVarSquadTorchGlow.GetValueOnGameThread(), 0.f);
    const double Now = World->GetTimeSeconds();
    for (int32 I = 0; I < MostTorches; ++I)
    {
        FTorch& T = Torch.Each[I];
        const APalmPed* const P = T.Man.Get();
        const FMan* const M = P ? Find(*P) : nullptr;
        const bool bLit = M && Lit(*M, At);
        T.Share = bLit ? FMath::FInterpConstantTo(T.Share, 1.f, DeltaSeconds, 6.f) : 0.f;       // a lamp goes out at once
        if (!bLit)
        {
            for (int32 K = 0; K < Parts; ++K) Show(I * Parts + K, 0.f, FTransform::Identity);
            T = FTorch();
            continue;
        }
        // Where he turns, and down to the ground there while he searches or runs; else on the player.
        const double Feet = P->GetActorLocation().Z - P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        const bool bSearches = M->Duty == EPalmDuty::Search, bRuns = M->Duty == EPalmDuty::Run || M->Duty == EPalmDuty::None;
        const double Far = bSearches || bRuns ? 750. : FMath::Max(FVector::Dist2D(At, Him), 200.), Down = At.Z - (bSearches || bRuns ? Feet : Him.Z + 10.);
        const double Hand = double(P->GetRosterIndex());
        const FRotator Points(-FMath::RadiansToDegrees(FMath::Atan2(Down, Far)) + 1.1 * FMath::Sin(Now * 2.3 + Hand), P->GetActorRotation().Yaw + 1.4 * FMath::Sin(Now * 1.7 + Hand * 2.), 0.);
        T.Way = T.Way.IsNearlyZero() ? Points.Vector() : FMath::VInterpTo(T.Way, Points.Vector(), DeltaSeconds, 11.f).GetSafeNormal();
        if (I == Torch.Turn)
        {
            FHitResult Hit;
            const FVector To = At + T.Way * Throws;
            T.bFalls = World->LineTraceSingleByObjectType(Hit, At, To, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PalmSquadTorch), false, P)) && !Hit.bStartPenetrating;
            if (T.bFalls) { T.Falls = Hit.ImpactPoint; T.Normal = Hit.ImpactNormal; }
        }

        const FVector ToCamera = Camera - At, Eye = ToCamera.GetSafeNormal();
        const double Away = ToCamera.Size(), Facing = Eye | T.Way;
        const float On = T.Share * Gain * float(1. - FMath::SmoothStep(.75, 1., Away / SeenFrom));
        const float Blinds = FMath::Pow(float(FMath::Clamp(Facing, 0., 1.)), 6.f);
        // Smaller than a head even from the front, or he has a white ball for a face. The bloom of the picture makes it wide enough.
        const double Size = FMath::Lerp(8., 20., double(Blinds)) * FMath::Clamp(Away / 1800., 1., 2.2);
        Show(I * Parts + Glare, On * FMath::Lerp(.25f, 1.1f, Blinds) * float(FMath::Clamp((Facing + .5) * 4., 0., 1.)), FTransform(FRotationMatrix::MakeFromZ(Eye).ToQuat(), At + T.Way * 5., FVector(Size / 100.)));

        // The beam turns round itself to the camera; from its end one sees none, only the glare.
        const double Long = FMath::Min(BeamLong, T.bFalls ? FVector::Dist(At, T.Falls) : BeamLong);
        const FVector Middle = At + T.Way * Long * .5, Out = (Camera - Middle).GetSafeNormal(), Across = Out - T.Way * (Out | T.Way);
        const float Beams = CVarSquadTorchBeam.GetValueOnGameThread();
        Show(I * Parts + Beam, Beams <= 0.f || Across.Size() < .15 || Long < 60. ? 0.f : On * Beams * .016f * float(FMath::Min(1., Across.Size() * 1.4)),
            FTransform(FRotationMatrix::MakeFromXZ(T.Way, Across.GetSafeNormal()).ToQuat(), Middle, FVector(Long / 100., .42, 1.)));

        // The patch: a round one, drawn out where the beam comes in flat. Between two looks it goes on along its plane.
        const double Into = -(T.Way | T.Normal);
        double Reaches = Into > .06 ? ((At - T.Falls) | T.Normal) / Into : 0.;
        const bool bPatch = T.bFalls && Reaches > 40. && Reaches < Throws * 1.1;
        if (!bPatch) { Show(I * Parts + Patch, 0.f, FTransform::Identity); continue; }
        const double Wide = 60. + Reaches * .26, Drawn = FMath::Min(Wide / FMath::Max(Into, .25), 700.);
        const FVector Lies = (T.Way + T.Normal * Into).GetSafeNormal();
        const FQuat Flat = (Lies.IsNearlyZero() ? FRotationMatrix::MakeFromZ(T.Normal) : FRotationMatrix::MakeFromZX(T.Normal, Lies)).ToQuat();
        Show(I * Parts + Patch, On * .02f * float(FMath::Clamp(900. / Reaches, .35, 1.3)), FTransform(Flat, At + T.Way * Reaches + T.Normal * 2.5, FVector(Drawn / 100., Wide / 100., 1.)));
    }
}
