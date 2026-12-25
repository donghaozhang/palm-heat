#include "PalmHedge.h"
#include "PalmSound.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmHedge, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarHedge(TEXT("palm.Hedge"), 1,
    TEXT("1 = a car that comes fast enough goes through a hedge and leaves a gap in it; 0 = as before, a hedge is a wall to every car."));
TAutoConsoleVariable<float> CVarHedgeKmh(TEXT("palm.Hedge.Kmh"), 20.f, TEXT("So fast a car has to come at a hedge to go through it, km/h across the hedge."));

constexpr int32 AtMost = 16;                // broken ones at a time: the next one holds every car again
constexpr int32 LeafCount = 320, LeavesEach = 110, LumpsEach = 4;
constexpr double GrowsAfter = 60., GrowsBeyond = 6000.;

const UStaticMesh* HedgeOf(const UPrimitiveComponent* Part)
{
    const auto* const Its = Cast<UStaticMeshComponent>(Part);
    // Many in one part are the end of the world, and that stays shut.
    const UStaticMesh* const Mesh = Its && !Its->IsA<UInstancedStaticMeshComponent>() ? Its->GetStaticMesh() : nullptr;
    return Mesh && Mesh->GetName().Contains(TEXT("Hedge")) ? Mesh : nullptr;
}

// Three leaves on a twig, 14 cm.
FPalmTiny Sprig()
{
    FPalmTiny Shape;
    const auto Leaf = [&Shape](const FVector& Foot, const FVector& Along, const FVector& Wide, int32 Slot)
    {
        Shape.Quad(Foot, Foot + Along * .55 + Wide, Foot + Along, Foot + Along * .55 - Wide, Slot);
    };
    Leaf(FVector(0., 0., 0.), FVector(8., 1., 2.), FVector(0., 2.6, .6), 0);
    Leaf(FVector(-2., 0., 0.), FVector(-1., 7.5, 1.5), FVector(2.4, .3, .8), 1);
    Leaf(FVector(-4., 0., 0.), FVector(-2., -7., 2.5), FVector(2.4, -.6, -.6), 0);
    Shape.Box(FVector(-3., 0., 0.), FVector(4.5, .3, .3), 2);
    return Shape;
}
}

// The shape of the leaves is made while the picture is still black, not when the first hedge breaks.
void UPalmHedge::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    if (CVarHedge.GetValueOnGameThread() != 0) Ready();
}

void UPalmHedge::Ready()
{
    if (LeafShape) return;
    const FLinearColor Tints[3] = {{.045f, .12f, .02f}, {.10f, .20f, .035f}, {.10f, .06f, .03f}};
    TArray<UMaterialInterface*> Paints;
    for (const FLinearColor& Tint : Tints) { LeafPaints.Add(PalmTinyPaint(this, Tint, .7f)); Paints.Add(LeafPaints.Last()); }
    LeafShape = Sprig().Make(this, Paints);
}

bool UPalmHedge::Through(const FHitResult& Hit, const FVector& Velocity, float ClosingCm, AActor& Car, float& Share)
{
    if (CVarHedge.GetValueOnGameThread() == 0 || ClosingCm * .036f < CVarHedgeKmh.GetValueOnGameThread() || !HedgeOf(Hit.GetComponent())) return false;
    UPalmHedge* const Self = Car.GetWorld() ? Car.GetWorld()->GetSubsystem<UPalmHedge>() : nullptr;
    return Self && Self->Break(Hit, Velocity, Car, Share);
}

bool UPalmHedge::Break(const FHitResult& Hit, const FVector& Velocity, AActor& Car, float& Share)
{
    UWorld* const World = GetWorld();
    auto* const Struck = Cast<UStaticMeshComponent>(Hit.GetComponent());
    const FVector Way = Velocity.GetSafeNormal2D();
    if (!World || !Struck || !Struck->IsVisible() || Way.IsNearlyZero()) return false;
    const double Began = FPlatformTime::Seconds(), Now = World->GetTimeSeconds(), Pace = Velocity.Size2D();
    const auto* const Hull = Cast<UBoxComponent>(Car.GetRootComponent());
    const double HalfWide = (Hull ? Hull->GetScaledBoxExtent().Y : 90.) + 28.;
    const double High = 2. * Struck->Bounds.BoxExtent.Z, Ground = Struck->Bounds.Origin.Z - Struck->Bounds.BoxExtent.Z + 5.;
    Share = FMath::Clamp(float(High / 700.), .1f, .3f);

    FVector Middle = Hit.ImpactPoint;
    double Gap = 2. * HalfWide;
    int32 Left = 0;
    FBroken* One = Broken.FindByPredicate([Struck](const FBroken& Each) { return Each.Holder.Get() == Struck->GetOwner(); });
    if (One)
    {
        // What was left of it beside an earlier gap.
        Cut(*Struck, *One, Way, Car.GetActorLocation(), HalfWide, Pace, Middle, Gap, Left);
        One->Last = Now;
        One->bLie = false;
    }
    else
    {
        if (Broken.Num() >= AtMost) return false;
        FActorSpawnParameters Spawn;
        Spawn.ObjectFlags |= RF_Transient;
        AActor* const Holder = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Spawn);
        if (!Holder) return false;
        auto* const Root = NewObject<USceneComponent>(Holder, NAME_None, RF_Transient);
        Holder->SetRootComponent(Root);
        Root->RegisterComponent();
        FBroken& New = Broken.AddDefaulted_GetRef();
        New.Holder = Holder;
        New.Since = New.Last = Now;
        Cut(*Struck, New, Way, Car.GetActorLocation(), HalfWide, Pace, Middle, Gap, Left);
        New.At = Middle;

        // Where one stands on another, the upper one would hang in the air.
        TArray<FOverlapResult> Above;
        World->OverlapMultiByObjectType(Above, Middle + FVector(0., 0., High * .5 + 110.), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeBox(FVector(40., 40., 60.)));
        for (const FOverlapResult& Each : Above)
            if (auto* const Upper = Cast<UStaticMeshComponent>(Each.GetComponent()); Upper && Upper != Struck && Upper->GetOwner() != Holder && Upper->IsVisible() && HedgeOf(Upper))
            {
                FVector Its;
                double Wide;
                int32 More = 0;
                Cut(*Upper, New, Way, Car.GetActorLocation(), HalfWide, Pace, Its, Wide, More);
                Share = FMath::Min(Share * 1.4f, .4f);
            }
        One = &New;
    }
    Scatter(Middle, Way, Pace, Gap, High, Ground);
    ++Times;
    const float Loud = FMath::Clamp(float(Pace) / 1800.f, .35f, 1.f);
    UPalmSound::Play(this, TEXT("footstep_grass"), Middle, Loud, .55f);
    UPalmSound::Play(this, TEXT("footstep_grass"), Middle, Loud * .8f, .8f);
    UPalmSound::Play(this, TEXT("impact_wood"), Middle, Loud * .45f, .7f);
    UE_LOG(LogPalmHedge, Display, TEXT("PALM_HEDGE through n=%d by=%s kmh=%.0f high=%.0f gap=%.0f left=%d lumps=%d takes=%.2f standing_broken=%d ms=%.2f at=%s"), Times, *Car.GetName(), Pace * .036, High, Gap, Left,
        One->Lumps.Num(), Share, Broken.Num(), (FPlatformTime::Seconds() - Began) * 1000., *Middle.ToCompactString());
    return true;
}

// Its box is cut where the car's way crosses the line it stands on. The pieces are the same shape, shorter: a hedge has no pattern one could count.
void UPalmHedge::Cut(UStaticMeshComponent& Was, FBroken& Into, const FVector& Way, const FVector& From, double HalfWide, double Pace, FVector& Middle, double& Gap, int32& Left)
{
    AActor* const Holder = Into.Holder.Get();
    const UStaticMesh* const Mesh = Was.GetStaticMesh();
    if (!Holder || !Mesh) return;
    const FTransform Stood = Was.GetComponentTransform();
    const FBox Box = Mesh->GetBoundingBox();
    const FVector Size = Box.GetSize(), Scale = Stood.GetScale3D().GetAbs().ComponentMax(FVector(.01));
    const int32 L = Size.X * Scale.X >= Size.Y * Scale.Y ? 0 : 1, T = 1 - L;
    const FVector P = Stood.InverseTransformPosition(From), D = Stood.GetRotation().UnrotateVector(Way);        // D in the measure of the world
    const double Lo = Box.Min[L], Hi = Box.Max[L], Across = FMath::Max(FMath::Abs(D[T]), .25), Unit = 1. / Scale[L];
    const double Cross = P[L] + (Box.GetCenter()[T] - P[T]) * Scale[T] * (D[T] < 0. ? -1. : 1.) / Across * D[L] * Unit;
    const double Half = (HalfWide + .5 * Size[T] * Scale[T] * FMath::Abs(D[L])) / Across * Unit;
    double A = FMath::Clamp(Cross - Half, Lo, Hi - 60. * Unit), B = FMath::Clamp(Cross + Half, Lo + 60. * Unit, Hi);
    if (A - Lo < 70. * Unit) A = Lo;
    if (Hi - B < 70. * Unit) B = Hi;
    if (B < A) Swap(A, B);

    const auto Of = [&](double From2, double To, double Thick, double High, const FVector& Moved, double Turned)
    {
        FVector S(1., 1., High), O(0., 0., Box.Min.Z * (1. - High));
        S[L] = (To - From2) / FMath::Max(Hi - Lo, 1.);
        O[L] = From2 - S[L] * Lo;
        S[T] = Thick;
        O[T] = Box.GetCenter()[T] * (1. - Thick);
        FTransform At = FTransform(FQuat::Identity, O, S) * Stood;
        const FVector Centre = At.TransformPosition(Box.GetCenter());
        const FQuat Turn(FVector::UpVector, Turned);
        At.SetLocation(Centre + Turn.RotateVector(At.GetLocation() - Centre) + Moved);
        At.SetRotation(Turn * At.GetRotation());
        return At;
    };
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const double From2 = Side ? B : Lo, To = Side ? Hi : A;
        if (To - From2 < 1.) continue;
        UStaticMeshComponent* const Rest = Piece(Was, *Holder, Of(From2, To, 1., 1., FVector::ZeroVector, 0.));
        if (!Rest) continue;
        // Not by the name of its profile: a hedge that was broken before and has grown again has none any more.
        Rest->SetCollisionObjectType(Was.GetCollisionObjectType());
        Rest->SetCollisionResponseToChannels(Was.GetCollisionResponseToChannels());
        Rest->SetCollisionEnabled(Was.GetCollisionEnabled());
        ++Left;
    }
    // What was in the way lies there in three lengths, none like the other.
    const double Third = (B - A) / 3.;
    const FVector2D Lies[3] = {{.13, .22}, {.09, -.15}, {.17, .1}};
    for (int32 I = 0; I < 3; ++I) Piece(Was, *Holder, Of(A + Third * (I - .15), A + Third * (I + 1.15), 1.15, Lies[I].X, Way * (15. + 18. * I), Lies[I].Y));

    const double High = Size.Z * Scale.Z;
    Middle = Stood.TransformPosition(FVector(L ? Box.GetCenter().X : .5 * (A + B), L ? .5 * (A + B) : Box.GetCenter().Y, Box.Min.Z)) + FVector(0., 0., High * .5);
    Gap = (B - A) * Scale[L];
    const FVector Right(-Way.Y, Way.X, 0.);
    for (int32 I = 0; I < LumpsEach; ++I)
    {
        const double Long = FMath::FRandRange(45., 95.), Out = (I - (LumpsEach - 1) * .5) / LumpsEach;
        FVector S;
        S[L] = Long / (Size[L] * Scale[L]);
        S[T] = FMath::FRandRange(38., 62.) / (Size[T] * Scale[T]);
        S.Z = FMath::FRandRange(30., 48.) / High;
        FTransform At = FTransform(FQuat::Identity, FVector::ZeroVector, S) * Stood;
        const FVector Goal = Middle + Right * (Out * Gap) + Way * 90. + FVector(0., 0., FMath::FRandRange(-.1, .3) * High);
        At.SetLocation(Goal - At.TransformVector(Box.GetCenter()));
        UStaticMeshComponent* const Lump = Piece(Was, *Holder, At);
        if (!Lump) continue;
        Lump->SetCollisionObjectType(ECC_PhysicsBody);
        Lump->SetCollisionResponseToAllChannels(ECR_Ignore);
        Lump->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
        Lump->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Lump->SetMassOverrideInKg(NAME_None, 5.f);
        Lump->SetLinearDamping(.55f);
        Lump->SetAngularDamping(1.6f);
        Lump->SetMaxDepenetrationVelocity(NAME_None, 150.f);
        Lump->SetSimulatePhysics(true);
        const double Go = FMath::Min(Pace, 2400.) * FMath::FRandRange(.55, .95);
        Lump->SetPhysicsLinearVelocity(Way * Go + Right * (Out * FMath::Min(Pace, 1600.) * .6) + FVector::UpVector * FMath::FRandRange(120., 330.));
        Lump->SetPhysicsAngularVelocityInRadians(FMath::VRand() * FMath::FRandRange(2., 6.));
        Into.Lumps.Add(Lump);
    }

    if (Was.GetOwner() != Holder)
    {
        Into.Were.Add(&Was);
        Into.Collided.Add(uint8(Was.GetCollisionEnabled()));
    }
    Was.SetVisibility(false, false);
    Was.SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

UStaticMeshComponent* UPalmHedge::Piece(const UStaticMeshComponent& Like, AActor& Holder, const FTransform& At) const
{
    auto* const Part = NewObject<UStaticMeshComponent>(&Holder, NAME_None, RF_Transient);
    Holder.AddInstanceComponent(Part);
    Part->SetMobility(EComponentMobility::Movable);
    Part->SetCanEverAffectNavigation(false);
    Part->SetGenerateOverlapEvents(false);
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetStaticMesh(Like.GetStaticMesh());
    for (int32 Slot = 0; Slot < Like.GetNumMaterials(); ++Slot) Part->SetMaterial(Slot, Like.GetMaterial(Slot));
    Part->SetReceivesDecals(false);
    Part->bAffectDistanceFieldLighting = false;
    Part->SetupAttachment(Holder.GetRootComponent());
    Part->RegisterComponent();
    Part->SetWorldTransform(At);
    return Part;
}

void UPalmHedge::Scatter(const FVector& Middle, const FVector& Way, double Pace, double Gap, double High, double Ground)
{
    Throw(Middle, Way, Pace, Gap, High, Ground, LeavesEach, false);
}

void UPalmHedge::Shed(const FVector& Foot, double High, double Wide, const FVector& Way, double Pace, int32 Count)
{
    if (CVarHedge.GetValueOnGameThread() != 0 && GetWorld()) Throw(Foot + FVector(0., 0., High * .5), Way, Pace, Wide, High, Foot.Z + 3., Count, true);
}

void UPalmHedge::Sweep(const FVector& At, double Round)
{
    bool bAny = false;
    for (int32 I = 0; I < Leaves.Num(); ++I)
        if (Leaves[I].bShed && Leaves[I].Size > 0.f && FVector::DistSquared2D(Leaves[I].At, At) < FMath::Square(Round)) { Leaves[I].Size = 0.f; Swarm.Park(I); bAny = true; }
    if (bAny) Swarm.Flush();
}

void UPalmHedge::Throw(const FVector& Middle, const FVector& Way, double Pace, double Gap, double High, double Ground, int32 Count, bool bShed)
{
    UWorld* const World = GetWorld();
    Ready();
    if (!LeafHolder && LeafShape)
    {
        LeafHolder = PalmTinyHolder(*World);
        if (LeafHolder && Swarm.Start(LeafHolder, LeafShape, LeafCount, false, Middle)) Leaves.SetNumZeroed(LeafCount);
    }
    if (Leaves.Num() == 0) return;
    const FVector Right(-Way.Y, Way.X, 0.);
    const double Go = FMath::Min(Pace, 2200.);
    for (int32 I = 0; I < Count; ++I)
    {
        FLeaf& Leaf = Leaves[NextLeaf];
        Leaf.bShed = bShed;
        const double Out = FMath::FRandRange(-1., 1.), Up = FMath::FRandRange(-.5, .6);
        Leaf.At = Middle + Right * (Out * Gap * .5) + FVector(0., 0., Up * High) + Way * FMath::FRandRange(-60., 90.);
        Leaf.V = Way * (Go * FMath::FRandRange(.15, 1.1)) + Right * (Out * Go * .28 + FMath::FRandRange(-90., 90.)) + FVector::UpVector * (FMath::FRandRange(60., 420.) + Go * .08);
        Leaf.Axis = FMath::VRand();
        Leaf.Angle = FMath::FRandRange(0.f, 6.28f);
        Leaf.Turn = FMath::FRandRange(-14.f, 14.f);
        Leaf.Size = FMath::FRandRange(.6f, 1.5f);
        Leaf.Ground = float(Ground + FMath::FRandRange(1., 4.));
        Leaf.Sway = FMath::FRandRange(0.f, 6.28f);
        Swarm.At[NextLeaf] = FTransform(FQuat(Leaf.Axis, Leaf.Angle), Leaf.At, FVector(Leaf.Size));
        NextLeaf = (NextLeaf + 1) % LeafCount;
    }
    Falling = 1;
}

void UPalmHedge::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!World) return;
    const double Now = World->GetTimeSeconds();
    if (Falling > 0)
    {
        Falling = 0;
        const float Dt = FMath::Min(DeltaSeconds, .05f), Slows = FMath::Exp(-Dt * 2.6f);
        for (int32 I = 0; I < Leaves.Num(); ++I)
        {
            FLeaf& Leaf = Leaves[I];
            if (Leaf.Size <= 0.f || Leaf.V.IsZero()) continue;
            ++Falling;
            Leaf.V *= Slows;
            Leaf.V.Z = FMath::Max(Leaf.V.Z - 700. * Dt, -170.);
            Leaf.Sway += Dt * 5.f;
            Leaf.Angle += Leaf.Turn * Dt;
            const double Rocks = Leaf.V.Z < -100. ? 45. : 0.;          // once it only falls it rocks from side to side
            Leaf.At += (Leaf.V + FVector(FMath::Sin(Leaf.Sway) * Rocks, FMath::Cos(Leaf.Sway * .8f) * Rocks, 0.)) * Dt;
            if (Leaf.At.Z <= Leaf.Ground)
            {
                Leaf.At.Z = Leaf.Ground;
                Leaf.V = FVector::ZeroVector;
                Leaf.Axis = FVector::UpVector;
            }
            Swarm.At[I] = FTransform(FQuat(Leaf.Axis, Leaf.Angle), Leaf.At, FVector(Leaf.Size));
        }
        Swarm.Flush();
    }
    if (Now < LooksAt) return;
    LooksAt = Now + .5;

    const bool bOff = CVarHedge.GetValueOnGameThread() == 0;
    const APlayerController* const PC = World->GetFirstPlayerController();
    const APawn* const Him = PC ? PC->GetPawn() : nullptr;
    for (int32 I = Broken.Num() - 1; I >= 0; --I)
    {
        FBroken& One = Broken[I];
        // The lumps are not worth more physics once they lie.
        if (!One.bLie && Now > One.Last + 3.)
        {
            bool bMoves = false;
            for (const TWeakObjectPtr<UStaticMeshComponent>& Each : One.Lumps)
                if (UStaticMeshComponent* const Lump = Each.Get(); Lump && Lump->IsSimulatingPhysics())
                {
                    if (Now < One.Last + 9. && Lump->GetPhysicsLinearVelocity().SizeSquared() > 150.) { bMoves = true; continue; }
                    Lump->SetSimulatePhysics(false);
                    Lump->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                }
            One.bLie = !bMoves;
        }
        AActor* const Holder = One.Holder.Get();
        const bool bSeen = Holder && Holder->WasRecentlyRendered(1.f);
        const bool bFar = !Him || FVector::DistSquared2D(Him->GetActorLocation(), One.At) > FMath::Square(GrowsBeyond);
        if (bOff || !Holder || (Now > One.Last + GrowsAfter && bFar && !bSeen)) Grow(I);
    }
}

void UPalmHedge::Grow(int32 I)
{
    FBroken& One = Broken[I];
    for (int32 K = 0; K < One.Were.Num(); ++K)
        if (UStaticMeshComponent* const Part = One.Were[K].Get())
        {
            Part->SetVisibility(true, false);
            Part->SetCollisionEnabled(ECollisionEnabled::Type(One.Collided[K]));
        }
    if (AActor* const Holder = One.Holder.Get()) Holder->Destroy();
    UE_LOG(LogPalmHedge, Display, TEXT("PALM_HEDGE grown after_s=%.0f at=%s"), GetWorld()->GetTimeSeconds() - One.Since, *One.At.ToCompactString());
    // Those that still fall as well when it was the last one. What the bushes have shed is theirs.
    const bool bAll = Broken.Num() == 1;
    for (int32 L = 0; L < Leaves.Num(); ++L)
        if (!Leaves[L].bShed && (bAll || (Leaves[L].V.IsZero() && FVector::DistSquared2D(Leaves[L].At, One.At) < FMath::Square(1500.)))) { Leaves[L].Size = 0.f; Swarm.Park(L); }
    Swarm.Flush();
    Broken.RemoveAt(I);
}
