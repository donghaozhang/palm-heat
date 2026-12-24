#include "PalmHouses.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "PhysicsEngine/BodySetup.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmHouses, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarHouses(TEXT("palm.Houses"), 1,
    TEXT("1 = the houses along the outer streets, which the map made without a body, stop people, cars, bullets and looks; 0 = as before, one goes through them."));

constexpr int32 ActorsAStep = 400;

// Large in every direction and down on the ground: not a card, a sky, a string of lamps or a tuft of grass.
bool IsHouse(const UStaticMeshComponent& Part)
{
    const FBoxSphereBounds& B = Part.Bounds;
    return Part.GetCollisionEnabled() == ECollisionEnabled::NoCollision && FMath::Min(B.BoxExtent.X, B.BoxExtent.Y) > 600. && B.BoxExtent.Z > 350. && B.BoxExtent.GetMax() < 15000.
        && B.Origin.Z - B.BoxExtent.Z < 150. && B.Origin.Z - B.BoxExtent.Z > -800. && Part.IsVisible() && !Part.bHiddenInGame && Part.GetOwner() && !Part.GetOwner()->IsHidden()
        && Part.GetStaticMesh() && Part.GetStaticMesh()->GetBodySetup() && Part.GetStaticMesh()->GetBodySetup()->AggGeom.GetElementCount() == 0;
}

// One that is still on its way is counted among them already.
int32 LevelsSeen(const UWorld& World)
{
    int32 Many = 0;
    for (const ULevel* const Each : World.GetLevels()) Many += Each && Each->bIsVisible ? 1 : 0;
    return Many;
}
}

void UPalmHouses::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!World || !World->HasBegunPlay()) return;
    const bool bTo = CVarHouses.GetValueOnGameThread() != 0;
    if (bTo != bOn)
    {
        bOn = bTo;
        if (!bOn) Take();
        bDone = false;
        Level = Actor = Looked = 0;
        Ms = 0.;
    }
    if (!bOn) return;
    if (bDone)
    {
        const double Now = FPlatformTime::Seconds();
        if (Now < LooksAt) return;
        LooksAt = Now + 2.;
        if (LevelsSeen(*World) == Levels) return;
        bDone = false;
        Level = Actor = Looked = 0;
        Ms = 0.;
    }
    if (!Black.Look(World) || !Black.bGround) return;
    if (Level == 0 && Actor == 0) Levels = LevelsSeen(*World);
    const double From = FPlatformTime::Seconds();
    bDone = Black.Build([this] { return Step(); });
    Ms += (FPlatformTime::Seconds() - From) * 1000.;
    if (bDone) UE_LOG(LogPalmHouses, Display, TEXT("PALM_HOUSES on=1 houses=%d shapes=%d boxes=%d looked=%d levels=%d ms=%.1f"), Given.Num(), Setups.Num(), Boxes, Looked, Levels, Ms);
}

bool UPalmHouses::Step()
{
    const TArray<ULevel*>& All = GetWorld()->GetLevels();
    for (int32 Left = ActorsAStep; Left > 0; --Left)
    {
        if (Level >= All.Num()) return true;
        const ULevel* const Its = All[Level];
        if (!Its || !Its->bIsVisible || Actor >= Its->Actors.Num()) { ++Level; Actor = 0; continue; }
        const auto* const Piece = Cast<AStaticMeshActor>(Its->Actors[Actor++]);
        UStaticMeshComponent* const Part = Piece ? Piece->GetStaticMeshComponent() : nullptr;
        ++Looked;
        if (Part && Part->IsRegistered() && IsHouse(*Part) && !Given.Contains(Part)) Give(*Part);
    }
    return false;
}

void UPalmHouses::Give(UStaticMeshComponent& House)
{
    UBodySetup* const Setup = House.GetStaticMesh()->GetBodySetup();
    if (!Setups.ContainsByPredicate([Setup](const FSetup& Each) { return Each.Setup == Setup; }))
    {
        Setups.Add({Setup, uint8(Setup->CollisionTraceFlag)});
        Setup->CollisionTraceFlag = CTF_UseComplexAsSimple;
        Setup->CreatePhysicsMeshes();
    }
    House.SetCanEverAffectNavigation(false);
    if (Setup->TriMeshGeometries.Num() > 0)
    {
        House.SetCollisionProfileName(TEXT("BlockAll"));
        Given.Add(&House);
        return;
    }
    // The eaves stand out from the walls on all sides.
    if (!Holder)
    {
        Holder = PalmTinyHolder(*GetWorld());
        if (!Holder) return;
    }
    const FBox Its = House.GetStaticMesh()->GetBoundingBox();
    const FTransform At = House.GetComponentTransform();
    auto* const Box = NewObject<UBoxComponent>(Holder, NAME_None, RF_Transient);
    Holder->AddInstanceComponent(Box);
    Box->SetBoxExtent(FVector(FMath::Max(Its.GetExtent().X - 70., 50.), FMath::Max(Its.GetExtent().Y - 70., 50.), Its.GetExtent().Z) * At.GetScale3D().GetAbs());
    Box->SetCollisionProfileName(TEXT("BlockAll"));
    Box->SetCanEverAffectNavigation(false);
    Box->SetupAttachment(Holder->GetRootComponent());
    Box->RegisterComponent();
    Box->SetWorldLocationAndRotation(At.TransformPosition(Its.GetCenter()), At.GetRotation());
    ++Boxes;
    Given.Add(&House);
}

// The shapes are the map's own and outlive this world.
void UPalmHouses::Deinitialize()
{
    for (const FSetup& Each : Setups)
        if (UBodySetup* const Setup = Each.Setup.Get()) Setup->CollisionTraceFlag = TEnumAsByte<ECollisionTraceFlag>(Each.Was);
    Setups.Reset();
    Super::Deinitialize();
}

void UPalmHouses::Take()
{
    for (const TWeakObjectPtr<UStaticMeshComponent>& Each : Given)
        if (UStaticMeshComponent* const House = Each.Get()) House->SetCollisionProfileName(TEXT("NoCollision"));
    for (const FSetup& Each : Setups)
        if (UBodySetup* const Setup = Each.Setup.Get()) Setup->CollisionTraceFlag = TEnumAsByte<ECollisionTraceFlag>(Each.Was);
    if (Holder) Holder->Destroy();
    Holder = nullptr;
    UE_LOG(LogPalmHouses, Display, TEXT("PALM_HOUSES on=0 houses=%d"), Given.Num());
    Given.Reset();
    Setups.Reset();
    Boxes = 0;
}
