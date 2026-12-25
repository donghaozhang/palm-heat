#include "PalmShrub.h"
#include "PalmHedge.h"
#include "PalmRoster.h"
#include "PalmSound.h"
#include "PalmVehicle.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "UObject/UObjectIterator.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmShrub, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarShrub(TEXT("palm.Shrub"), 1,
    TEXT("1 = a car presses the bushes down that it goes over, and those beside it lean away; 0 = as before, their leaves come out of its bonnet."));

constexpr double BedCell = 600., BushLargest = 200.;            // cm; the rounder ones stand far from every street
constexpr double CarsWithin = 9000., StandsAfter = 45., StandsBeyond = 6000.;
constexpr int32 BentAtMost = 200;
constexpr double Ahead = .045;                                  // s; it takes a bush so long to go down, and the bonnet is not to be over it before
constexpr float FlatCm = 24.f, LeansDeg = 24.f, ShakesDeg = 5.f;

FIntPoint BedOf(const FVector& P) { return FIntPoint(FMath::FloorToInt32(P.X / BedCell), FMath::FloorToInt32(P.Y / BedCell)); }

int32 LevelsIn(const UWorld& World)
{
    int32 Many = 0;
    for (const ULevel* const Each : World.GetLevels()) Many += Each && Each->bIsVisible ? 1 : 0;
    return Many;
}
}

void UPalmShrub::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!World || !World->HasBegunPlay()) return;
    if (CVarShrub.GetValueOnGameThread() == 0)
    {
        if (All.Num()) StandAll();
        Tries = 0;
        return;
    }
    if (All.IsEmpty())
    {
        if ((Tries < 3 || LevelsIn(*World) != Levels) && Black.Look(World) && Black.bGround) Find();
        return;
    }
    const APlayerController* const PC = World->GetFirstPlayerController();
    if (!PC || World->IsPaused()) return;
    FVector Eye;
    FRotator Look;
    PC->GetPlayerViewPoint(Eye, Look);
    const double Now = World->GetTimeSeconds();
    int32 Turn = int32(GFrameCounter % 3);
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(World))
    {
        const APalmVehicle* const Car = Each.Get();
        if (!Car || (Car != PC->GetPawn() && Turn++ % 3 != 0) || Car->IsHidden()) continue;         // his own in every frame
        if (Car->GetVehicleKind() != EPalmVehicleKind::Car && Car->GetVehicleKind() != EPalmVehicleKind::Bike) continue;
        if (FVector::DistSquared2D(Car->GetActorLocation(), Eye) < FMath::Square(CarsWithin)) Press(*Car, Now);
    }

    for (int32 I = Bent.Num() - 1; I >= 0; --I)
    {
        FBent& One = Bent[I];
        const float Since = float(Now - One.Held), Free = Since - .15f, Down = Since < .2f ? One.Press : 0.f;
        One.Most = FMath::Max(One.Most, Down);
        // What was only touched stands up again, what lay flat stays low.
        const float Goal = FMath::Max(Down, One.Most * One.Most * .8f);
        if (FMath::Abs(Goal - One.Is) < .004f && (Free <= 0.f || Free > 1.8f)) continue;         // under a car that stands there as well
        One.Is += (Goal - One.Is) * (1.f - FMath::Exp(-DeltaSeconds * (Goal > One.Is ? 24.f : 1.6f)));
        const float Shake = Free > 0.f && Free < 1.7f ? ShakesDeg * FMath::Min(1.f, 2.f * One.Most) * FMath::Exp(-2.6f * Free) * FMath::Sin(15.f * Free) : 0.f;
        if (!Draw(One, Shake)) Forget(I);
    }

    if (Now < LooksAt) return;
    LooksAt = Now + .5;
    for (int32 I = Bent.Num() - 1; I >= 0; --I)
    {
        const FVector To = All[Bent[I].Bush].Foot - Eye;
        const double Far = To.Size2D();
        if (Now > Bent[I].Held + StandsAfter && Far > StandsBeyond && (Far > 2.5 * StandsBeyond || FVector::DotProduct(To.GetSafeNormal(), Look.Vector()) < .3)) Stand(I);
    }
    bStale |= LevelsIn(*World) != Levels;
    if (bStale && Bent.IsEmpty())
    {
        All.Reset();
        Tries = 0;
    }
}

void UPalmShrub::Find()
{
    const double Began = FPlatformTime::Seconds();
    UWorld* const World = GetWorld();
    ++Tries;
    Cells.Reset();
    Levels = LevelsIn(*World);
    bStale = false;
    int32 Parts = 0;
    for (TObjectIterator<UInstancedStaticMeshComponent> It; It; ++It)
    {
        UInstancedStaticMeshComponent* const Part = *It;
        if (!IsValid(Part) || Part->GetWorld() != World || !Part->IsRegistered() || !Part->GetStaticMesh() || !Part->GetStaticMesh()->GetName().Contains(TEXT("Shrub"))) continue;
        const AActor* const Owner = Part->GetOwner();
        if (!Owner || Owner->GetClass()->GetName().Contains(TEXT("Landscape"))) continue;
        const FVector Size = Part->GetStaticMesh()->GetBoundingBox().GetSize();
        FTransform At;
        for (int32 I = 0; I < Part->GetInstanceCount(); ++I)
        {
            if (!Part->GetInstanceTransform(I, At, true)) continue;
            const FVector Scale = At.GetScale3D().GetAbs();
            const double Round = .45 * FMath::Min(Size.X * Scale.X, Size.Y * Scale.Y);
            if (Round > BushLargest || Round < 15.) continue;
            FBush& New = All.AddDefaulted_GetRef();
            New.Part = Part;
            New.Index = I;
            New.Foot = At.GetLocation();
            New.Round = float(Round);
            New.High = float(FMath::Max(Size.Z * Scale.Z, 1.));
            Cells.FindOrAdd(BedOf(New.Foot)).Add(All.Num() - 1);
        }
        ++Parts;
    }
    UE_LOG(LogPalmShrub, Display, TEXT("PALM_SHRUB on=1 bushes=%d parts=%d ms=%.1f"), All.Num(), Parts, (FPlatformTime::Seconds() - Began) * 1000.);
}

void UPalmShrub::Press(const APalmVehicle& Car, double Now)
{
    const auto* const Hull = Cast<UBoxComponent>(Car.GetRootComponent());
    if (!Hull) return;
    const FTransform Frame(Hull->GetComponentQuat(), Hull->GetComponentLocation());
    const FVector Half = Hull->GetScaledBoxExtent();
    const double Goes = Car.GetSignedSpeed() * Ahead, Back = -Half.X + FMath::Min(Goes, 0.), Front = Half.X + FMath::Max(Goes, 0.);
    const FVector Reach(Half.Size2D() + FMath::Abs(Goes) + BushLargest);
    const FIntPoint From = BedOf(Frame.GetLocation() - Reach), To = BedOf(Frame.GetLocation() + Reach);
    const bool bMoves = Car.GetSpeedKmh() > 1.5f;
    for (int32 X = From.X; X <= To.X; ++X)
        for (int32 Y = From.Y; Y <= To.Y; ++Y)
        {
            const auto* const In = Cells.Find(FIntPoint(X, Y));
            if (!In) continue;
            for (const int32 Which : *In)
            {
                // One that stands by a parked car stays as the map has it.
                if (!bMoves && All[Which].Bent == INDEX_NONE) continue;
                const FVector P = Frame.InverseTransformPositionNoScale(All[Which].Foot);
                if (P.Z > Half.Z || P.Z < -Half.Z - 110.) continue;         // it jumps over it
                const FVector Out(P.X - FMath::Clamp(P.X, Back, Front), P.Y - FMath::Clamp(P.Y, -Half.Y, Half.Y), 0.);
                const float Deep = 1.f - float(Out.Size2D()) / All[Which].Round;
                if (Deep < .05f || (All[Which].Bent == INDEX_NONE && !Bend(Which, Car, Now))) continue;
                FBent& One = Bent[All[Which].Bent];
                One.Press = One.Held == Now ? FMath::Max(One.Press, Deep) : Deep;
                One.Held = Now;
                if (const FVector Away = Frame.TransformVectorNoScale(Out).GetSafeNormal2D(); !Away.IsNearlyZero()) One.Away = Away;
            }
        }
}

bool UPalmShrub::Bend(int32 Which, const APalmVehicle& Car, double Now)
{
    const FBush& Bush = All[Which];
    const UInstancedStaticMeshComponent* const Part = Bush.Part.Get();
    FTransform Stood;
    if (!Part || !Part->GetInstanceTransform(Bush.Index, Stood, true) || !Stood.GetLocation().Equals(Bush.Foot, 1.)) { bStale = true; return false; }
    if (Bent.Num() >= BentAtMost)
    {
        // The farthest one stands again for it.
        int32 Out = 0;
        double Far = -1.;
        for (int32 I = 0; I < Bent.Num(); ++I)
            if (const double D = FVector::DistSquared2D(All[Bent[I].Bush].Foot, Bush.Foot); D > Far) { Far = D; Out = I; }
        Stand(Out);
    }
    const FVector Forward = Car.GetActorForwardVector().GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector), Way = Car.GetSignedSpeed() < 0.f ? -Forward : Forward;
    All[Which].Bent = Bent.Num();
    FBent& New = Bent.AddDefaulted_GetRef();
    New.Bush = Which;
    New.Stood = Stood;
    New.Away = Way;
    ++Times;

    const double Pace = Car.GetSpeedKmh() / .036;
    if (Pace > 250.)
    {
        if (UPalmHedge* const Leaves = GetWorld()->GetSubsystem<UPalmHedge>()) Leaves->Shed(Bush.Foot, Bush.High, Bush.Round * 1.6, Way, Pace * .6, FMath::Clamp(FMath::RoundToInt32(Pace / 110.), 4, 14));
        if (Now > HeardAt + .12)
        {
            HeardAt = Now;
            UPalmSound::Play(this, TEXT("footstep_grass"), Bush.Foot, FMath::Clamp(float(Pace) / 1900.f, .2f, .75f), FMath::FRandRange(.52f, .75f));
        }
    }
    if (Now > SaidAt + 1.)
    {
        SaidAt = Now;
        UE_LOG(LogPalmShrub, Display, TEXT("PALM_SHRUB down n=%d by=%s kmh=%.0f high=%.0f bent=%d at=%s"), Times, *Car.GetName(), Pace * .036, Bush.High, Bent.Num(), *Bush.Foot.ToCompactString());
    }
    return true;
}

// Its foot stays where it is: the part then changes this one and does not sort all of them again, and the change goes to the renderer by itself. On its way down it first draws in and leans
// away from the car, then it lies flat, a little wider than it stood. So the leaves stay out of the car.
bool UPalmShrub::Draw(const FBent& One, float Shake)
{
    const FBush& Bush = All[One.Bush];
    UInstancedStaticMeshComponent* const Part = Bush.Part.Get();
    FTransform At;
    if (!Part || !Part->GetInstanceTransform(Bush.Index, At, true) || !At.GetLocation().Equals(Bush.Foot, 1.)) { bStale = true; return false; }
    const float Is = FMath::Clamp(One.Is, 0.f, 1.f), Flat = FMath::Clamp(FlatCm / Bush.High, .12f, .5f);
    const double Wide = 1. - .3 * FMath::Sin(UE_PI * Is) + .14 * Is * Is, High = 1. - (1. - Flat) * FMath::Pow(Is, .7f);
    const double Lean = LeansDeg * 6.75 * Is * FMath::Square(1. - Is) + Shake;
    At = One.Stood;
    At.SetRotation(FQuat(FVector::CrossProduct(FVector::UpVector, One.Away), FMath::DegreesToRadians(Lean)) * One.Stood.GetRotation());
    At.SetScale3D(One.Stood.GetScale3D() * FVector(Wide, Wide, High));
    return Part->UpdateInstanceTransform(Bush.Index, At, true, false, true);
}

void UPalmShrub::Stand(int32 I)
{
    Bent[I].Is = 0.f;
    Draw(Bent[I], 0.f);
    if (UPalmHedge* const Leaves = GetWorld()->GetSubsystem<UPalmHedge>()) Leaves->Sweep(All[Bent[I].Bush].Foot, 1200.);
    Forget(I);
}

void UPalmShrub::Forget(int32 I)
{
    All[Bent[I].Bush].Bent = INDEX_NONE;
    Bent.RemoveAtSwap(I);
    if (Bent.IsValidIndex(I)) All[Bent[I].Bush].Bent = I;
}

void UPalmShrub::StandAll()
{
    const int32 Many = Bent.Num();
    while (Bent.Num()) Stand(Bent.Num() - 1);
    if (UPalmHedge* const Leaves = GetWorld()->GetSubsystem<UPalmHedge>()) Leaves->Sweep(FVector::ZeroVector, 1.e9);
    UE_LOG(LogPalmShrub, Display, TEXT("PALM_SHRUB on=0 stood_up=%d of=%d"), Many, Times);
    All.Reset();
    Cells.Reset();
    bStale = false;
}
