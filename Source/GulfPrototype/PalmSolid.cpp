#include "PalmSolid.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/ShapeComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "PhysicsEngine/BodySetup.h"
#include "UObject/UObjectIterator.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmSolid, Log, All);

namespace
{
struct FSolidWay { float X0, Y0, Z0, X1, Y1, Z1; };
const FSolidWay SolidWays[] = {
#define PALM_WALK_STRIP(Id, Tier, X0, Y0, Z0, X1, Y1, Z1, Half, Clear, Dip) {X0, Y0, Z0, X1, Y1, Z1},
#include "PalmMapBeach_Walk.inl"
#undef PALM_WALK_STRIP
};

constexpr double Beside = 1500.;                    // so far from a path it is looked at
constexpr double Knee = 35., Chest = 135.;          // what is wholly below or above does not bother anybody
constexpr double StepsUp = 38.;                     // his feet, UCharacterMovementComponent::MaxStepHeight
constexpr double Share = .001;                      // s of a frame
constexpr int32 Lines = 24;                         // of each kind in the log
const TCHAR* const KindNames[] = {TEXT("open"), TEXT("hidden"), TEXT("big"), TEXT("hollow"), TEXT("blocked"), TEXT("step"), TEXT("hole")};

FAutoConsoleCommandWithWorldAndArgs CmdSolidScan(TEXT("palm.Solid.Scan"),
    TEXT("palm.Solid.Scan [metres]: looks for what is seen but not there, and for what is there but not seen, round him and beside the paths, and writes it into the log (PALM_SOLID)."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (UPalmSolid* const Its = World ? World->GetSubsystem<UPalmSolid>() : nullptr) Its->Scan(Args.Num() ? FCString::Atof(*Args[0]) : 150.f);
    }));

bool StopsPeople(const UPrimitiveComponent& Part)
{
    return Part.IsQueryCollisionEnabled() && Part.GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block;
}

bool HasBody(const UStaticMesh& Mesh)
{
    const UBodySetup* const Setup = Mesh.GetBodySetup();
    return Setup && (Setup->AggGeom.GetElementCount() > 0 || Setup->CollisionTraceFlag == CTF_UseComplexAsSimple);
}
}

void UPalmSolid::Scan(float Metres)
{
    UWorld* const World = GetWorld();
    const APlayerController* const PC = World ? World->GetFirstPlayerController() : nullptr;
    const APawn* const Pawn = PC ? PC->GetPawn() : nullptr;
    if (!Pawn) return;
    Him = Pawn->GetActorLocation();
    Reach = FMath::Clamp(Metres, 10.f, 5000.f) * 100.;
    Parts.Reset();
    Ways.Reset();
    Finds.Reset();
    Compared.Reset();
    Next = NextOne = Frames = Looked = 0;
    Walked = AllMs = WorstMs = 0.;
    bStood = false;
    for (const FSolidWay& Way : SolidWays)
    {
        const FVector A(Way.X0, Way.Y0, Way.Z0), B(Way.X1, Way.Y1, Way.Z1);
        if (FMath::PointDistToSegment(Him, A, B) < Reach) Ways.Add({A, B});
    }
    const double From = FPlatformTime::Seconds();
    for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
        if (It->GetWorld() == World && It->IsRegistered() && (It->IsA<UStaticMeshComponent>() || It->IsA<UShapeComponent>()) && !Cast<APawn>(It->GetOwner())
            && FVector::DistSquared2D(It->Bounds.Origin, Him) < FMath::Square(Reach + Beside + It->Bounds.SphereRadius)) Parts.Add(*It);
    WorstMs = AllMs = (FPlatformTime::Seconds() - From) * 1000.;
    Stage = EStage::Parts;
    UE_LOG(LogPalmSolid, Display, TEXT("PALM_SOLID begins at=%s metres=%.0f parts=%d ways=%d list_ms=%.1f"), *Him.ToCompactString(), Reach / 100., Parts.Num(), Ways.Num(), AllMs);
}

void UPalmSolid::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const double From = FPlatformTime::Seconds();
    while (Stage != EStage::Rests && FPlatformTime::Seconds() - From < Share)
    {
        if (Stage == EStage::Parts) { if (PartStep()) { Stage = EStage::Ways; Next = 0; } }
        else if (WayStep()) { Stage = EStage::Rests; Tell(); }
    }
    const double Ms = (FPlatformTime::Seconds() - From) * 1000.;
    AllMs += Ms;
    WorstMs = FMath::Max(WorstMs, Ms);
    ++Frames;
}

double UPalmSolid::Nearest(const FBox& Box, double& Foot) const
{
    double Least = UE_BIG_NUMBER;
    for (const FWay& Way : Ways)
    {
        const FVector On = FMath::ClosestPointOnSegment(FVector(Box.GetCenter().X, Box.GetCenter().Y, Way.A.Z), Way.A, Way.B);
        const double X = FMath::Max3(Box.Min.X - On.X, On.X - Box.Max.X, 0.), Y = FMath::Max3(Box.Min.Y - On.Y, On.Y - Box.Max.Y, 0.), Off = FMath::Sqrt(X * X + Y * Y);
        if (Off < Least) { Least = Off; Foot = On.Z; }
    }
    return Least;
}

void UPalmSolid::Found(EKind Kind, FName What, double Off, const FVector& At, const FVector& Size)
{
    FFound* One = Finds.FindByPredicate([Kind, What](const FFound& Each) { return Each.Kind == Kind && Each.What == What; });
    if (!One) One = &Finds.Add_GetRef({What, Kind, 0, UE_BIG_NUMBER, At, Size});
    ++One->Many;
    if (Off < One->Off) { One->Off = Off; One->At = At; One->Size = Size; }
}

bool UPalmSolid::PartStep()
{
    if (Next >= Parts.Num()) return true;
    const UPrimitiveComponent* const Part = Parts[Next].Get();
    const auto Done = [this] { ++Next; NextOne = 0; return false; };
    if (!Part || !Part->IsRegistered()) return Done();
    const AActor* const Owner = Part->GetOwner();
    const bool bSeen = Part->IsVisible() && !Part->bHiddenInGame && Owner && !Owner->IsHidden();
    const auto* const Drawn = Cast<UStaticMeshComponent>(Part);
    if (!Drawn)
    {
        // A box, a ball or a capsule is never seen.
        if (StopsPeople(*Part)) Judge(*Part, Part->Bounds.GetBox(), false, true, Part->GetClass()->GetFName());
        return Done();
    }
    const UStaticMesh* const Mesh = Drawn->GetStaticMesh();
    if (!Mesh) return Done();
    const bool bStops = StopsPeople(*Part) && HasBody(*Mesh);
    if (!bSeen && !bStops) return Done();
    const auto* const Many = Cast<UInstancedStaticMeshComponent>(Part);
    if (!Many) { Judge(*Part, Part->Bounds.GetBox(), bSeen, bStops, Mesh->GetFName()); return Done(); }
    if (NextOne >= Many->GetInstanceCount()) return Done();
    FTransform At;
    if (Many->GetInstanceTransform(NextOne++, At, true))
    {
        const FBox Box = Mesh->GetBoundingBox().TransformBy(At);
        if (FVector::DistSquared2D(Box.GetCenter(), Him) < FMath::Square(Reach + Beside)) Judge(*Part, Box, bSeen, bStops, Mesh->GetFName());
    }
    return false;
}

void UPalmSolid::Judge(const UPrimitiveComponent& Part, const FBox& Box, bool bSeen, bool bStops, FName What)
{
    ++Looked;
    double Foot = 0.;
    const double Off = Nearest(Box, Foot);
    const FVector Size = Box.GetSize();
    if (Off > Beside || Box.Max.Z < Foot + Knee || Box.Min.Z > Foot + Chest) return;
    if (!bSeen) { Found(Hidden, What, Off, Box.GetCenter(), Size); return; }
    if (bStops)
    {
        if (const auto* const Drawn = Cast<UStaticMeshComponent>(&Part); Drawn && !Drawn->IsA<UInstancedStaticMeshComponent>() && Size.GetMax() < 1200.) Compare(*Drawn, Box, Off, What);
        return;
    }
    if (FMath::Max(Size.X, Size.Y) < 12.) return;
    // What stands inside something solid, or lies on it, does not need a body of its own.
    const FVector Half = (Box.GetExtent() * .6).ComponentMax(FVector(5.));
    FVector Middle = Box.GetCenter();
    Middle.Z = FMath::Clamp(Middle.Z, Foot + Knee, Foot + Chest);
    if (GetWorld()->OverlapBlockingTestByChannel(Middle, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeBox(FVector(FMath::Min(Half.X, 60.), FMath::Min(Half.Y, 60.), FMath::Min(Half.Z, 30.))),
        FCollisionQueryParams(SCENE_QUERY_STAT(PalmSolidIn), false))) return;
    Found(Open, What, Off, Box.GetCenter(), Size);
}

// Rays from all sides at the height of his hips, at this part alone: what is drawn against what stops.
void UPalmSolid::Compare(const UStaticMeshComponent& Part, const FBox& Box, double Off, FName What)
{
    bool bWas = false;
    Compared.Add(What, &bWas);
    if (bWas)
    {
        for (const EKind Kind : {Big, Hollow})
            if (Finds.ContainsByPredicate([Kind, What](const FFound& Each) { return Each.Kind == Kind && Each.What == What; })) Found(Kind, What, Off, Box.GetCenter(), Box.GetSize());
        return;
    }
    auto& Its = const_cast<UStaticMeshComponent&>(Part);
    const FVector Middle = Box.GetCenter();
    const double Far = Box.GetExtent().Size2D() + 30.;
    FCollisionQueryParams Simple(SCENE_QUERY_STAT(PalmSolidBody), false), Fine(SCENE_QUERY_STAT(PalmSolidSeen), true);
    int32 Rays = 0, Larger = 0, Missing = 0;
    for (const double High : {.3, .6})
        for (int32 K = 0; K < 12; ++K)
        {
            const FVector Way = FRotator(0., K * 30. + 7., 0.).Vector();
            const FVector From(Middle.X - Way.X * Far, Middle.Y - Way.Y * Far, FMath::Min(FMath::Lerp(Box.Min.Z, Box.Max.Z, High), Box.Min.Z + 120.));
            FHitResult Stops, Seen;
            const bool bStops = Its.LineTraceComponent(Stops, From, From + Way * 2. * Far, Simple), bSeen = Its.LineTraceComponent(Seen, From, From + Way * 2. * Far, Fine);
            ++Rays;
            if (bStops && (!bSeen || Seen.Distance > Stops.Distance + 45.)) ++Larger;
            if (bSeen && !bStops) ++Missing;
        }
    if (Larger * 3 >= Rays) Found(Big, What, Off, Middle, Box.GetSize());
    if (Missing * 4 >= Rays) Found(Hollow, What, Off, Middle, Box.GetSize());
}

// A metre at a time, on the path itself and half a metre beside it: closed is what none of the three gets through.
bool UPalmSolid::WayStep()
{
    if (Next >= Ways.Num()) return true;
    const FWay& Way = Ways[Next];
    const double Long = FVector::Dist2D(Way.A, Way.B);
    if (Walked > Long) { ++Next; Walked = 0.; bStood = false; return false; }
    const FVector Along = (Way.B - Way.A).GetSafeNormal2D(), Aside(-Along.Y, Along.X, 0.);
    FVector At = FMath::Lerp(Way.A, Way.B, Walked / FMath::Max(Long, 1.));
    Walked += 100.;
    if (FVector::DistSquared2D(At, Him) > FMath::Square(Reach)) { bStood = false; return false; }
    const UWorld* const World = GetWorld();
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmSolidWay), false);
    FHitResult Ground;
    if (!World->LineTraceSingleByChannel(Ground, At + FVector(0., 0., 120.), At - FVector(0., 0., 300.), ECC_Pawn, Query))
    {
        Found(Hole, TEXT("ground"), 0., At, FVector::ZeroVector);
        bStood = false;
        return false;
    }
    if (Ground.GetActor() && Ground.GetActor()->IsA<APawn>()) return false;
    const FVector Here = Ground.ImpactPoint;
    if (bStood)
    {
        const FCollisionShape Body = FCollisionShape::MakeCapsule(30.f, 60.f);
        const FVector Lift(0., 0., StepsUp + 64.);
        FHitResult First;
        int32 Shut = 0;
        for (const double Out : {0., 55., -55.})
        {
            FHitResult Met;
            if (World->SweepSingleByChannel(Met, Stood + Aside * Out + Lift, Here + Aside * Out + Lift, FQuat::Identity, ECC_Pawn, Body, Query) && !(Met.GetActor() && Met.GetActor()->IsA<APawn>())) ++Shut;
            if (Out == 0.) First = Met;
        }
        if (Here.Z - Stood.Z > StepsUp) Found(StepUp, First.GetComponent() ? First.GetComponent()->GetFName() : FName(TEXT("ground")), 0., Here, FVector(0., 0., Here.Z - Stood.Z));
        else if (Shut == 3)
        {
            const auto* const Its = Cast<UStaticMeshComponent>(First.GetComponent());
            Found(Blocked, Its && Its->GetStaticMesh() ? Its->GetStaticMesh()->GetFName() : First.GetComponent() ? First.GetComponent()->GetClass()->GetFName() : NAME_None, 0., First.ImpactPoint, FVector::ZeroVector);
        }
    }
    Stood = Here;
    bStood = true;
    return false;
}

void UPalmSolid::Tell()
{
    Finds.Sort([](const FFound& A, const FFound& B) { return A.Kind != B.Kind ? A.Kind < B.Kind : A.Off != B.Off ? A.Off < B.Off : A.Many > B.Many; });
    int32 Shapes[Kinds] = {}, Many[Kinds] = {};
    for (const FFound& Each : Finds)
    {
        Many[Each.Kind] += Each.Many;
        if (++Shapes[Each.Kind] <= Lines)
            UE_LOG(LogPalmSolid, Display, TEXT("PALM_SOLID %s what=%s many=%d off_way=%.0f from_him=%.0f size=%.0fx%.0fx%.0f at=%s"), KindNames[Each.Kind], *Each.What.ToString(), Each.Many, Each.Off,
                FVector::Dist2D(Each.At, Him), Each.Size.X, Each.Size.Y, Each.Size.Z, *Each.At.ToCompactString());
    }
    UE_LOG(LogPalmSolid, Display, TEXT("PALM_SOLID ends metres=%.0f looked=%d ways=%d open=%d/%d hidden=%d/%d big=%d/%d hollow=%d/%d blocked=%d/%d step=%d/%d hole=%d frames=%d all_ms=%.0f worst_ms=%.1f"),
        Reach / 100., Looked, Ways.Num(), Shapes[Open], Many[Open], Shapes[Hidden], Many[Hidden], Shapes[Big], Many[Big], Shapes[Hollow], Many[Hollow], Shapes[Blocked], Many[Blocked],
        Shapes[StepUp], Many[StepUp], Many[Hole], Frames, AllMs, WorstMs);
    Parts.Empty();
    Ways.Empty();
    Finds.Empty();
}
