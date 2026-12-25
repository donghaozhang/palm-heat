#include "PalmDrips.h"

#include "PalmCityState.h"
#include "PalmFrontage.h"
#include "PalmShopFronts.h"
#include "PalmShopShapes.h"
#include "PalmWestEnd.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
TAutoConsoleVariable<int32> CVarDrips(TEXT("palm.Drips"), 150, TEXT("How many drops fall at once from the awnings and canopies near the camera when it pours, 0 to 240. 0 = none, as before."));

constexpr int32 DripBits = 72, DripEdges = 3;       // what jumps up from the ground, and from how many edges it drips: few, so that the drops of a tongue follow one another like a string of beads
constexpr double DripNear = 1800., DripPull = 980.;

/** A drop along +X, one long and one wide: thin where it comes from, round in front. */
FPalmTiny DripShape()
{
    const FPalmTiny::FRing Rings[] = {{-.5f, 0.f, .04f, .04f}, {0.f, 0.f, .26f, .26f}, {.3f, 0.f, .5f, .5f}, {.44f, 0.f, .36f, .36f}, {.5f, 0.f, .1f, .1f}};
    FPalmTiny Shape;
    Shape.Loft(Rings, 5, 0);
    return Shape;
}
}

void UPalmDrips::Deinitialize()
{
    Holder = nullptr;       // it goes with the world
    Clear();
    Super::Deinitialize();
}

void UPalmDrips::Clear()
{
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    Kept.Reset();
    Swarm = FPalmSwarm();
    Drops.Reset();
    Bits.Reset();
    Best.Reset();
    bRuns = false;
    Shown = -1.f;
}

void UPalmDrips::Gather()
{
    const UPalmWestEnd* const West = GetWorld()->GetSubsystem<UPalmWestEnd>();
    UPalmShopFronts* const Fronts = GetWorld()->GetSubsystem<UPalmShopFronts>();
    const UPalmFrontage* const Floors = GetWorld()->GetSubsystem<UPalmFrontage>();
    const bool bShops = West && West->IsGrounded() && Fronts && Fronts->IsWanted();
    const uint64 Now = 1 + (bShops ? uint64(West->Raised()) * 2 : 0) + (uint64(Floors ? Floors->Edges().Num() : 0) << 32);
    if (Now == Seen) return;
    Seen = Now;
    Edges.Reset();
    Best.Reset();
    if (bShops)
    {
        // As PalmShopShapes hangs them over the pavement, by quarter: how far out, how high, and at how many tiles, tongues or grooves.
        struct FRim { double Out, Up; int32 Places; };
        const FRim Rims[PalmShopShapes::Quarters] = {{177., 304., 24}, {187., 325., 30}, {174., 292., 20}, {178., 288., 16}, {180., 308., 23}, {181., 306., 44}};
        for (const FPalmShopSite& Site : West->Sites())
        {
            const FRim& Rim = Rims[(Site.Quarter % PalmShopShapes::Quarters + PalmShopShapes::Quarters) % PalmShopShapes::Quarters];
            Edges.Add({Site.At.TransformPosition(FVector(Rim.Out, 302., Rim.Up)), Site.At.TransformPosition(FVector(Rim.Out, -302., Rim.Up)), Site.At.GetLocation().Z, Rim.Places});
        }
    }
    if (Floors) for (const PalmFrontShapes::FEdge& Each : Floors->Edges()) Edges.Add({Each.A, Each.B, Each.Ground, FMath::Max(1, FMath::RoundToInt32(FVector::Dist(Each.A, Each.B) / 12.5))});
}

void UPalmDrips::Choose(const FVector& Near)
{
    Gather();
    TArray<TPair<double, int32>, TInlineAllocator<32>> By;
    for (int32 I = 0; I < Edges.Num(); ++I)
        if (const double Off = FMath::PointDistToSegmentSquared(Near, Edges[I].A, Edges[I].B); Off < FMath::Square(DripNear)) By.Emplace(Off, I);
    By.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
    Best.Reset();
    for (int32 I = 0; I < FMath::Min(DripEdges, By.Num()); ++I) Best.Add(By[I].Value);
}

void UPalmDrips::Move(float DeltaSeconds, float Runs, const FVector& Eye)
{
    static const FQuat Down = FRotator(-90., 0., 0.).Quaternion();
    const float Step = FMath::Min(DeltaSeconds, .05f);
    // From farther away a drop is less than a dot of the picture and would only flicker.
    const auto Wide = [&Eye](const FVector& At) { return FMath::Max(1., FVector::Dist(At, Eye) * .0014); };
    for (int32 I = 0; I < Drops.Num(); ++I)
    {
        FDrop& Drop = Drops[I];
        if (!Drop.bOn)
        {
            Swarm.Park(I);
            Drop.Waits -= Step;
            if (Drop.Waits > 0.f || Best.Num() == 0) continue;
            // Rather from the one that is nearest than from the last.
            const FEdge& Edge = Edges[Best[FMath::Min(FMath::RandHelper(Best.Num()), FMath::RandHelper(Best.Num()))]];
            // The first half second it hangs there and grows. In a downpour it runs without that.
            const double Along = (FMath::RandHelper(Edge.Places) + .5 + FMath::FRandRange(-.12, .12)) / Edge.Places;
            Drop = {FMath::Lerp(Edge.A, Edge.B, Along), Edge.Ground, FMath::FRandRange(.05f, .5f) * (1.2f - Runs), 0.f, true};
            continue;
        }
        const double Fat = Wide(Drop.At);
        if (Drop.Waits > 0.f)
        {
            Drop.Waits -= Step;
            const double Size = Fat * FMath::Clamp(1.1 - Drop.Waits * 1.6, .3, 1.);
            Swarm.At[I] = FTransform(Down, Drop.At - FVector(0., 0., Size * .6), FVector(Size * 1.3, Size, Size));
            continue;
        }
        Drop.Falls += float(DripPull) * Step;
        Drop.At.Z -= Drop.Falls * Step;
        if (Drop.At.Z > Drop.Ground + 2.) { Swarm.At[I] = FTransform(Down, Drop.At, FVector(Fat * 1.6 + Drop.Falls * .034, Fat, Fat)); continue; }
        Swarm.Park(I);
        Drop.bOn = false;
        Drop.Waits = FMath::FRandRange(.0f, .9f) * FMath::Max(0.f, 1.05f - Runs) * 2.f;
        for (int32 K = 0; K < 3; ++K)
        {
            const double Turn = FMath::FRandRange(0., UE_DOUBLE_TWO_PI), Fast = FMath::FRandRange(35., 85.);
            Bits[NextBit] = {FVector(Drop.At.X, Drop.At.Y, Drop.Ground + 1.), FVector(FMath::Cos(Turn) * Fast, FMath::Sin(Turn) * Fast, FMath::FRandRange(80., 150.)), Drop.Ground, true};
            NextBit = (NextBit + 1) % Bits.Num();
        }
    }
    for (int32 I = 0; I < Bits.Num(); ++I)
    {
        FBit& Bit = Bits[I];
        const int32 At = Drops.Num() + I;
        if (!Bit.bOn) { Swarm.Park(At); continue; }
        Bit.Goes.Z -= DripPull * Step;
        Bit.At += Bit.Goes * Step;
        Bit.bOn = Bit.At.Z > Bit.Ground;
        if (!Bit.bOn) { Swarm.Park(At); continue; }
        const double Fat = Wide(Bit.At) * .7;
        Swarm.At[At] = FTransform(Bit.Goes.ToOrientationQuat(), Bit.At, FVector(Fat * 1.5 + Bit.Goes.Size() * .02, Fat, Fat));
    }
    Swarm.Flush();
}

void UPalmDrips::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    const int32 Asked = FMath::Clamp(CVarDrips.GetValueOnGameThread(), 0, 240);
    const FPalmCityState& Sky = PalmCity::Now(World);
    // What lies on the cloth goes on running off for some time, ever less.
    const float Runs = Asked == 0 ? 0.f : FMath::Clamp(FMath::Max(Sky.Rain, (Sky.Wet - .5f) * .5f), 0.f, 1.f);
    const APlayerController* const PC = World->GetFirstPlayerController();
    if (Runs < .06f || !PC || !PC->PlayerCameraManager || (bRuns && !IsValid(Holder)))
    {
        if (bRuns || Holder) { Clear(); UE_LOG(LogTemp, Display, TEXT("PALM_DRIPS off")); }
        return;
    }
    const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
    if (const double Now = World->GetTimeSeconds(); Now >= LooksAt || LooksAt > Now + 1.) { LooksAt = Now + .3; Choose(Eye + PC->PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal2D() * 500.); }
    if (!bRuns)
    {
        if (Best.Num() == 0) return;
        Holder = PalmTinyHolder(*World);
        // A drop has no colour: it shows the sky behind whoever looks at it, turned upside down, and by night the lamps.
        UMaterialInstanceDynamic* const Water = PalmTinyLight(this, FLinearColor::Black);
        UStaticMesh* const Shape = DripShape().Make(this, {Water}, false);
        Kept = {Water, Shape};
        if (!Holder || !Water || !Shape || !Swarm.Start(Holder, Shape, Asked + DripBits, false, Eye)) { Clear(); return; }
        Drops.SetNum(Asked);
        for (FDrop& Drop : Drops) Drop.Waits = FMath::FRandRange(0.f, 1.2f);
        Bits.SetNum(DripBits);
        bRuns = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_DRIPS on edges=%d near=%d drops=%d rain=%.2f"), Edges.Num(), Best.Num(), Drops.Num(), Sky.Rain);
    }
    if (Drops.Num() != Asked) { Clear(); return; }
    if (const float Shines = FMath::Lerp(.80f, .24f, FMath::Clamp(PalmCity::Dark(World) * 1.6f, 0.f, 1.f)); FMath::Abs(Shines - Shown) > .01f)
        if (UMaterialInstanceDynamic* const Water = Cast<UMaterialInstanceDynamic>(Kept[0])) { Shown = Shines; Water->SetVectorParameterValue(TEXT("Glow"), FLinearColor(.88f, .95f, 1.f) * Shines); }
    if (Best.Num() == 0 && !Drops.ContainsByPredicate([](const FDrop& Each) { return Each.bOn; }) && !Bits.ContainsByPredicate([](const FBit& Each) { return Each.bOn; })) return;
    Move(DeltaSeconds, Runs, Eye);
}
