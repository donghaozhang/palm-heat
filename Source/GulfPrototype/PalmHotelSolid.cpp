#include "PalmHotelLobby.h"
#include "PalmVehicle.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

using namespace PalmHN;

namespace PalmSolid
{
constexpr FMaskFilter Slab = 1 << 3, House = 1 << 4, Rubble = 1 << 5, Cars = House | Rubble;
constexpr double Slow = 120.;

bool Touches(const UStaticMeshComponent& Part, const UCapsuleComponent& Body, float More, const FVector& Shift = FVector::ZeroVector)
{
    const float R = Body.GetScaledCapsuleRadius() + More, H = Body.GetScaledCapsuleHalfHeight() + More;
    const FVector At = Body.GetComponentLocation() + Shift;
    if (Part.Bounds.GetBox().ComputeSquaredDistanceToPoint(At) > FMath::Square(H + 1.f)) return false;
    return Part.OverlapComponent(At, Body.GetComponentQuat(), FCollisionShape::MakeCapsule(R, H));
}
}

void UPalmHotelLobby::LetCarsPass(UWorld& World)
{
    for (TActorIterator<APalmVehicle> It(&World); It; ++It)
        if (It->Hull && (It->Hull->GetMoveIgnoreMask() & PalmSolid::Cars) != PalmSolid::Cars) It->Hull->SetMoveIgnoreMask(It->Hull->GetMoveIgnoreMask() | PalmSolid::Cars);
}

void UPalmHotelLobby::SlideOff(UWorld& World)
{
    UStaticMeshComponent* Part = Batches.IsValidIndex(GroundBatch) ? Batches[GroundBatch].Part.Get() : nullptr;
    if (!Part) return;
    const FBox Round = Part->Bounds.GetBox().ExpandBy(400.);
    for (TActorIterator<APalmVehicle> It(&World); It; ++It)
    {
        UBoxComponent* Hull = It->Hull;
        if (!Hull || !Round.IsInside(Hull->GetComponentLocation())) continue;
        const FVector At = Hull->GetComponentLocation();
        FVector& Was = Stood.FindOrAdd(*It, FVector(1.e9));
        const FMaskFilter Mask = Hull->GetMoveIgnoreMask();
        const bool bFree = (Mask & PalmSolid::Slab) != 0, bHeld = FVector::DistSquared(At, Was) < 1. && It->Road.Velocity.SizeSquared2D() > 3600.;
        Was = At;
        if (!bFree && !bHeld) continue;
        const bool bOn = Part->OverlapComponent(At, Hull->GetComponentQuat(), FCollisionShape::MakeBox(Hull->GetScaledBoxExtent() + FVector(2.)));
        if (bOn == bFree) continue;
        if (bOn) Part->SetMaskFilterOnBodyInstance(PalmSolid::Slab);
        Hull->SetMoveIgnoreMask(bOn ? Mask | PalmSolid::Slab : Mask & ~PalmSolid::Slab);
        UE_LOG(LogTemp, Display, TEXT("PALM_LOBBY slides_off=%d car=%s at=(%.0f,%.0f,%.0f) t=%.2f"), bOn ? 1 : 0, *It->GetName(), At.X, At.Y, At.Z, Clock());
    }
}

bool UPalmHotelLobby::MayStand(const APawn& His)
{
    const APalmVehicle* Car = Cast<APalmVehicle>(&His);
    return !Car || Car->Road.Velocity.SizeSquared() < FMath::Square(PalmSolid::Slow);
}

uint8 UPalmHotelLobby::Lets(const APalmVehicle& Car)
{
    const UPalmHotelLobby* Lido = In(&Car);
    const bool bInside = Lido && Lido->bBuilt && FBox(FVector(-300., -300., -200.), FVector(Lido->HouseW + 300., Lido->HouseL + 300., 400.)).IsInside(Lido->ToWorld.InverseTransformPosition(Car.GetActorLocation()));
    return bInside ? PalmSolid::House | PalmSolid::Rubble : PalmSolid::Rubble;
}

// -PalmHotelRecorded: the walls and the rubble let him through, as in the recorded clips. It has a switch of its own because
// -PalmHotelNewCollapse=, which only says at which hit the corners go, is always on the release's command line.
bool UPalmHotelNew::Recorded()
{
    static const bool bClip = FParse::Param(FCommandLine::Get(), TEXT("PalmHotelRecorded"));
    return bClip;
}

void UPalmHotelNew::CarryHim(double Now)
{
    UWorld* World = GetWorld();
    const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
    const APawn* His = PC ? PC->GetPawn() : nullptr;
    const FVector At = His ? His->GetActorLocation() : FVector::ZeroVector;
    const FBox Lot = FBox(FVector(-3000., -3000., -600.), FVector(HouseW + 3000., HouseL + 3000., HouseH)).TransformBy(ToWorld);
    const bool bNear = His && !Recorded() && Lot.IsInsideOrOn(At) && UPalmHotelLobby::MayStand(*His);
    if (!bNear && Carrying == 0) return;
    const double Start = FPlatformTime::Seconds();
    const ACharacter* Him = Cast<ACharacter>(His);
    FVector Way = FVector::ZeroVector;
    bool bHeld = false;
    if (Him)
    {
        const UCharacterMovementComponent* Move = Him->GetCharacterMovement();
        const bool bGoes = Move && (Move->GetCurrentAcceleration().SizeSquared2D() > 1. || Move->IsFalling());
        if (!bGoes || FVector::DistSquared(At, HeldAt) > FMath::Square(40.)) { HeldAt = At; HeldSince = Now; }
        else if (Now - HeldSince > .7) { bHeld = true; HeldSince = Now; Way = Move->GetCurrentAcceleration().GetSafeNormal2D() * 35.; }
    }
    TArray<const UCapsuleComponent*> People;
    bool bAsked = false;
    if (bNear) UPalmHotelLobby::LetCarsPass(*World);
    int32 Turned = 0;
    Carrying = 0;
    for (FBody& B : Bodies)
    {
        if (B.bLive) B.Wide = -1.;
        else if (B.Wide < 0.)
        {
            const UStaticMeshComponent* Part = B.Part.Get();
            B.Lies = Part ? Part->Bounds.Origin : FVector(1.e9);
            B.Wide = Part ? Part->Bounds.SphereRadius : 0.;
        }
        const double Off = FVector::Dist(B.Lies, At) - B.Wide;
        bool bWant = bNear && !B.bLive && B.Size > 20. && Now > B.LetUntil && Off < 600.;
        if (bWant == B.bSolid && !(bWant && bHeld && Off < 140.)) { Carrying += B.bSolid; continue; }
        UStaticMeshComponent* Part = B.Part.Get();
        if (!Part) { B.bSolid = false; continue; }
        if (bWant && B.bSolid && (PalmSolid::Touches(*Part, *Him->GetCapsuleComponent(), 10.f, FVector(0., 0., 12.)) || PalmSolid::Touches(*Part, *Him->GetCapsuleComponent(), 10.f, Way + FVector(0., 0., 12.)))) { bWant = false; B.LetUntil = Now + 1.5; ++LetGo; }
        if (bWant && !B.bSolid)
        {
            if (Turned >= 80 && Off > 200.) continue;
            if (!bAsked)
            {
                bAsked = true;
                for (TActorIterator<ACharacter> It(World); It; ++It) if (It->GetCapsuleComponent() && FVector::DistSquared(It->GetActorLocation(), At) < FMath::Square(1000.)) People.Add(It->GetCapsuleComponent());
            }
            bool bThere = false;
            for (const UCapsuleComponent* One : People) if (PalmSolid::Touches(*Part, *One, -1.f)) { bThere = true; break; }
            if (bThere) continue;
            ++Turned;
            Part->SetMaskFilterOnBodyInstance(PalmSolid::Rubble);
            Part->SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Increase, 60.f));
        }
        if (bWant != B.bSolid) { B.bSolid = bWant; Part->SetCollisionResponseToChannel(ECC_Pawn, bWant ? ECR_Block : ECR_Ignore); }
        Carrying += B.bSolid;
    }
    if (Carrying > 0 && Now > SaidAt + 5.)
    {
        SaidAt = Now;
        UE_LOG(LogTemp, Display, TEXT("PALM_HOTELNEW_CARRY house=%s solid=%d of=%d him=(%.0f,%.0f,%.0f) let_go=%d ms=%.2f t=%.2f"), *HolderTag().ToString(), Carrying, Bodies.Num(), At.X, At.Y, At.Z, LetGo, (FPlatformTime::Seconds() - Start) * 1000., Now);
    }
}

void UPalmHotelLobby::Harden()
{
    if (Recorded()) return;
    UWorld* World = GetWorld();
    const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
    const APawn* His = PC ? PC->GetPawn() : nullptr;
    const FBox House = FBox(FVector(-460., -510., -200.), FVector(HouseW + 90., HouseL + 70., HouseH)).ShiftBy(ToWorld.GetLocation());
    const double Far = His ? FMath::Sqrt(House.ComputeSquaredDistanceToPoint(His->GetActorLocation())) : 1.e9;
    const bool bFoot = His && !His->IsA<APalmVehicle>() && Far < 2500.;
    if (Far < 2500.) SlideOff(*World);
    const bool bOut = bFoot || (His && Far < 500. && UPalmHotelLobby::MayStand(*His));
    if (!bOut && !bHard) return;
    const double Start = FPlatformTime::Seconds();
    if (bOut) LetCarsPass(*World);
    const ACharacter* Him = Cast<ACharacter>(His);
    int32 Set = 0, In = 0;
    for (int32 I = 0; I < Batches.Num(); ++I)
    {
        UStaticMeshComponent* Part = Batches[I].Part.Get();
        if (I == GroundBatch || !Part) continue;
        const ECollisionResponse Body = bOut ? ECR_Block : ECR_Ignore, Lens = bFoot ? ECR_Block : ECR_Ignore;
        if (Part->GetCollisionResponseToChannel(ECC_Pawn) != Body)
        {
            if (bOut && Him && PalmSolid::Touches(*Part, *Him->GetCapsuleComponent(), -2.f)) { ++In; continue; }
            Part->SetMaskFilterOnBodyInstance(PalmSolid::House);
            Part->SetCollisionResponseToChannel(ECC_Pawn, Body);
            ++Set;
        }
        if (Part->GetCollisionResponseToChannel(ECC_Camera) != Lens) Part->SetCollisionResponseToChannel(ECC_Camera, Lens);
    }
    if (bHard != bOut) UE_LOG(LogTemp, Display, TEXT("PALM_LOBBY solid=%d lens=%d parts=%d he_stands_in=%d far=%.0f ms=%.1f t=%.2f"), bOut ? 1 : 0, bFoot ? 1 : 0, Set, In, Far, (FPlatformTime::Seconds() - Start) * 1000., Clock());
    bHard = bOut;
}

bool UPalmHotelLobby::Reaches(const FVector& Where, float Radius) const
{
    if (!bBuilt || Recorded()) return false;
    const FBox House(FVector(-80., -80., 0.), FVector(HouseW + 80., HouseL + 80., HouseH));
    return House.ComputeSquaredDistanceToPoint(ToWorld.InverseTransformPosition(Where)) <= FMath::Square(FMath::Clamp(double(Radius), 100., 900.) * .6);
}

FString UPalmHotelLobby::Blast(const FVector& Where, float Radius)
{
    if (!Reaches(Where, Radius)) return TEXT("too far from the Lido");
    const FVector Hit = ToWorld.InverseTransformPosition(Where);
    TArray<int32> Bits, Boards, Made;
    for (int32 I = 0, Was = Pieces.Num(); I < Was; ++I)
    {
        if (Pieces[I].State != EState::Stands || Pieces[I].Layer != ELayer::Fit || Pieces[I].Batch == GroundBatch || Pieces[I].Parts.Num() < 2) continue;
        if (Pieces[I].Box.ComputeSquaredDistanceToPoint(Hit) > FMath::Square(260.)) continue;
        Unjoin(I, Bits);
        for (int32 B : Bits) { const FVector E = Pieces[B].Box.GetSize(); if (E.GetMax() > 70. && E.GetMin() > 2.) Boards.Add(B); }
    }
    if (Boards.Num()) Fracture(Boards, ELayer::Fit, [](const FVector& P) { return 26. * (1. + .55 * double(FMath::PerlinNoise3D(P / 40.))); }, 1500, Made);
    const FString Result = BlastAt(Where, Radius);
    Harden();
    UE_LOG(LogTemp, Display, TEXT("PALM_LOBBY blast at=(%.0f,%.0f,%.0f) boards=%d %s"), Where.X, Where.Y, Where.Z, Boards.Num(), *Result);
    return Result;
}

void UPalmHotelLobby::LoseCorners()
{
    const FVector At = Hits.Last().At;
    const double Off[4] = { FMath::Abs(At.X), FMath::Abs(HouseL - At.Y), FMath::Abs(At.Y), FMath::Abs(HouseW - At.X) };
    const FVector Ways[4] = { FVector(-1., 0., 0.), FVector(0., 1., 0.), FVector(0., -1., 0.), FVector(1., 0., 0.) };
    int32 K = 0;
    for (int32 I = 1; I < 4; ++I) if (Off[I] < Off[K]) K = I;
    FVector Mid(FMath::Clamp(At.X, 300., HouseW - 300.), FMath::Clamp(At.Y, 300., HouseL - 300.), 0.);
    if (Off[K] < 350.) { if (K == 0) Mid.X = 0.; else if (K == 1) Mid.Y = HouseL; else if (K == 2) Mid.Y = 0.; else Mid.X = HouseW; }
    LoseBay(Mid, Ways[K]);
}

void UPalmHotelLobby::Grenade(const UObject* WorldContext, const FVector& At)
{
    if (UPalmHotelLobby* Lido = In(WorldContext)) Lido->Blast(At, 620.f);
}
