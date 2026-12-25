// A police car that stands behind a car that does not move: it looks for a gap beside it, goes back if it has to, and drives through.
#include "PalmPoliceNear.h"
#include "PalmPoliceCrew.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"

#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<int32> CVarPoliceRound(TEXT("palm.Police.Round"), 1, TEXT("0: a police car behind a car that does not move waits there, and never reverses (as before)"));

// How fast it would like to go, and the car that keeps it from it.
struct FWish
{
    TWeakObjectPtr<const APalmVehicle> Of, By;
    float Pace = 0.f;
    uint64 Frame = 0;
};

struct FWayRound
{
    enum EStage : uint8 { Waits, Backs, Passes };
    TWeakObjectPtr<const APalmVehicle> Of, Round;
    EStage Stage = Waits;
    FVector Way = FVector::ForwardVector, Beside = FVector::RightVector, RoundAt = FVector::ZeroVector, BackFrom = FVector::ZeroVector;
    double Line = 0., Near = 0., Far = 0.;      // where it passes, along Beside; where the other car begins and ends, along Way
    double Back = 0.;
    double StoodSince = -1., Since = 0., StageSince = 0., HeldSince = -1., RestUntil = 0.;
    int32 Again = 0;
};

#if !UE_BUILD_SHIPPING
FAutoConsoleCommandWithWorldAndArgs CmdPoliceRoundTry(TEXT("palm.Police.Round.Try"), TEXT("palm.Police.Round.Try S: the cars of the traffic within 120 m of him stand still for S seconds, so that the police have to go round them"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (World) FPalmPoliceNear::HoldTraffic(*World, Args.Num() > 0 ? FCString::Atof(*Args[0]) : 40.f);
    }));
#endif

FWish Wishes[2];
FWayRound Rounds[2];

template <typename T> T* Its(T (&All)[2], const APalmVehicle& V)
{
    for (T& Each : All) if (Each.Of.Get() == &V) return &Each;
    return nullptr;
}
template <typename T> T& ItsOwn(T (&All)[2], const APalmVehicle& V)
{
    if (T* const Found = Its(All, V)) return *Found;
    static int32 Next = 0;
    T* Free = nullptr;
    for (T& Each : All) if (!Each.Of.IsValid()) Free = &Each;
    if (!Free) Free = &All[Next++ & 1];
    *Free = T();
    Free->Of = &V;
    return *Free;
}

// A car seen from above.
struct FFrom
{
    FVector2D At, Ahead, Half;
    explicit FFrom(const APalmVehicle& Car)
    {
        const UBoxComponent* const Box = Cast<UBoxComponent>(Car.GetRootComponent());
        const FVector Size = Box ? Box->GetUnscaledBoxExtent() : Car.GetHullExtentOld(), F = Car.GetActorForwardVector().GetSafeNormal2D();
        At = FVector2D(Car.GetActorLocation());
        Ahead = FVector2D(F);
        Half = FVector2D(Size.X, Size.Y);
    }
    double Along(const FVector2D& Axis) const { return Half.X * FMath::Abs(Ahead | Axis) + Half.Y * FMath::Abs(FVector2D(-Ahead.Y, Ahead.X) | Axis); }
    bool Meets(const FFrom& Other, double Room) const
    {
        for (const FVector2D& Axis : { Ahead, FVector2D(-Ahead.Y, Ahead.X), Other.Ahead, FVector2D(-Other.Ahead.Y, Other.Ahead.X) })
            if (FMath::Abs((Other.At - At) | Axis) > Along(Axis) + Other.Along(Axis) + Room) return false;
        return true;
    }
};

bool Counts(const APalmVehicle& V, const APalmVehicle& W)
{
    const EPalmVehicleKind Kind = W.GetVehicleKind();
    return &W != &V && (Kind == EPalmVehicleKind::Car || Kind == EPalmVehicleKind::Bike) && (!W.IsHidden() || FPalmPoliceNear::Wreck(W))
        && FVector::DistSquared2D(W.GetActorLocation(), V.GetActorLocation()) < FMath::Square(5000.) && FMath::Abs(W.GetActorLocation().Z - V.GetActorLocation().Z) < 300.;
}
}

bool FPalmPoliceNear::MayBack() { return CVarPoliceRound.GetValueOnGameThread() != 0; }

bool FPalmPoliceNear::GoesRound(const APalmVehicle& V)
{
    const FWayRound* const R = MayBack() ? Its(Rounds, V) : nullptr;
    return R && R->Stage != FWayRound::Waits;
}

void FPalmPoliceNear::RoundOver(const APalmVehicle& V)
{
    if (FWayRound* const R = Its(Rounds, V)) *R = FWayRound();
    if (FWish* const Mine = Its(Wishes, V)) *Mine = FWish();
}

void FPalmPoliceNear::HoldTraffic(UWorld& World, float Seconds)
{
    const APlayerController* const PC = World.GetFirstPlayerController();
    const APawn* const Him = PC ? PC->GetPawn() : nullptr;
    int32 Many = 0;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(&World))
        if (APalmVehicle* const W = Each.Get(); Him && W && W->IsInTraffic() && !W->bPatrolUnit && FVector::DistSquared2D(W->GetActorLocation(), Him->GetActorLocation()) < FMath::Square(12000.))
        {
            W->HaltUntil = World.GetTimeSeconds() + Seconds;
            ++Many;
        }
    UE_LOG(LogTemp, Display, TEXT("PALM_POLICEROUND try cars=%d for=%.0f t=%.2f"), Many, Seconds, World.GetTimeSeconds());
}

void FPalmPoliceNear::Wish(const APalmVehicle& V, float Pace)
{
    FWish& Mine = ItsOwn(Wishes, V);
    Mine.Pace = Pace;
    Mine.Frame = GFrameCounter;
    Mine.By = nullptr;
}

float FPalmPoliceNear::Wished(const APalmVehicle& V)
{
    const FWish* const Mine = Its(Wishes, V);
    return Mine && Mine->Frame + 2 >= GFrameCounter ? Mine->Pace : 0.f;
}

void FPalmPoliceNear::HeldBy(const APalmVehicle& V, const APalmVehicle* By)
{
    if (FWish* const Mine = Its(Wishes, V); Mine && Mine->Frame == GFrameCounter) Mine->By = By;
}

bool FPalmPoliceNear::Round(APalmVehicle& V, float& Want)
{
    UWorld* const World = V.GetWorld();
    const FWish* const Mine = Its(Wishes, V);
    if (!World || !Mine) return false;
    FWayRound& R = ItsOwn(Rounds, V);
    if (CVarPoliceRound.GetValueOnGameThread() == 0 || Mine->Frame != GFrameCounter) { R.Stage = FWayRound::Waits; R.StoodSince = -1.; return false; }

    const double Now = World->GetTimeSeconds();
    const FFrom Me(V);
    const FVector Here = V.GetActorLocation(), Fwd = V.GetActorForwardVector().GetSafeNormal2D();
    // How far it could go back, up to so much.
    const auto Behind = [&](double Most) -> double
    {
        FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmPoliceRoundBack), false, &V);
        const FVector From = Here - Fwd * (Me.Half.X + 20.) + FVector(0., 0., 95. - double(V.GroundOffset));
        FHitResult Hit;
        const bool bHit = World->SweepSingleByChannel(Hit, From, From - Fwd * (Most + 60.), Fwd.ToOrientationQuat(), ECC_Pawn, FCollisionShape::MakeBox(FVector(15., Me.Half.Y - 5., 45.)), Query);
        return bHit ? FMath::Max(0., double(Hit.Distance) - 60.) : Most;
    };
    const auto Ends = [&](const TCHAR* Why, double Rest)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_POLICEROUND ends unit=%s id=%s why=%s at=(%.0f,%.0f) after=%.1f again=%d t=%.2f"), *V.GetName(), *V.ModelId, Why, Here.X, Here.Y, Now - R.Since, R.Again, Now);
        // It may stand beside others still, who drive off by now, or be over the line of a light.
        if (R.Stage == FWayRound::Passes && Rows() && !Swat(V)) TakeCare(V, 4.);
        R.Stage = FWayRound::Waits;
        R.StoodSince = -1.;
        R.RestUntil = Now + Rest;
        return false;
    };

    if (R.Stage == FWayRound::Waits)
    {
        const APalmVehicle* const By = Mine->By.Get();
        if (!By || Mine->Pace < 150.f || Want > 60.f || FMath::Abs(V.Speed) > 60.f || By->Road.Velocity.Size2D() > 60. || Now < R.StoodSince) { R.StoodSince = -1.; return false; }
        if (R.StoodSince < 0.) R.StoodSince = Now;
        // Whoever waits at a light does so for a while; anybody else in the traffic may drive on in a moment. On its way past him it has no time for that.
        const bool bPasses = FPalmPoliceCrew::Passes(V);
        if (Now - R.StoodSince < (bPasses ? .6 : By->IsInTraffic() ? Rows() && AtRed(*By) ? .5 : 2.2 : 1.2) || (Now < R.RestUntil && R.RestUntil < Now + 20.)) return false;

        // The street's own direction, not that of the car, which may stand askew by now.
        R.Way = Fwd;
        LaneAlong(Here, Fwd, R.Way);
        R.Beside = FVector(-R.Way.Y, R.Way.X, 0.);
        const FVector2D Way(R.Way), Side(R.Beside);
        struct FOther { double At, Aside, Long, Wide, Goes; };
        TArray<FOther, TInlineAllocator<32>> Others;
        FOther Row = {};
        for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(World))
        {
            const APalmVehicle* const W = Each.Get();
            if (!W || !Counts(V, *W)) continue;
            const FFrom Box(*W);
            const FVector2D To = Box.At - Me.At;
            const FOther One = { To | Way, To | Side, Box.Along(Way), Box.Along(Side), double(FVector::DotProduct(W->Road.Velocity, R.Way)) };
            Others.Add(One);
            if (W == By) Row = One;
        }
        // Who stands before that one in the same row, as at a light, is passed with it: between them there is no room to come back.
        const double Near = Row.At - Row.Long;
        double Far = Row.At + Row.Long;
        int32 Many = 1;
        for (bool bMore = Rows(); bMore && Many < 9;)
        {
            bMore = false;
            for (const FOther& One : Others)
                if (FMath::Abs(One.Goes) < 100. && FMath::Abs(One.Aside - Row.Aside) < 160. && One.At > Row.At && One.At - One.Long < Far + 700. && One.At + One.Long > Far + 1.) { Far = One.At + One.Long; ++Many; bMore = true; }
        }
        const double Past = Far + 2. * Me.Half.X + 150., Clear = Many > 1 ? FMath::Max(4000., Past + 2000.) : 4000.;      // so far nobody may come
        // The truck keeps to the road or waits, and so does the car that goes past him: on the pavement stand the tables, and there he runs.
        double Left = 0., Right = 0.;
        const bool bKerbs = (bPasses || Swat(V)) && KerbRoom(Here, R.Way, Me.Half.Y, Left, Right);
        const bool bSoon = !bKerbs && By->IsInTraffic() && Now - R.StoodSince < 2.2;      // behind a row at a light: over the pavement only if the middle of the road stays shut
        struct FGap { double Aside, Cost; };
        TArray<FGap, TInlineAllocator<32>> Gaps;
        for (const FOther& One : Others)
        {
            if (One.At < -200. || One.At - One.Long > Far + 800. || FMath::Abs(One.Goes) > 150.) continue;
            for (const double Sign : { -1., 1. })
            {
                const double S = One.Aside + Sign * (Me.Half.Y + One.Wide + 55.);
                if (FMath::Abs(S) > 1000. || (bSoon && S > 0.) || (bKerbs && (S > Right || -S > Left))) continue;
                bool bFree = true;
                for (const FOther& W : Others)
                {
                    const double From = W.At - W.Long, To = W.At + W.Long;
                    const bool bOnLine = FMath::Abs(W.Aside - S) < Me.Half.Y + W.Wide + 30.;
                    if (W.Goes > 250. && From > Far) continue;              // it drives on before us
                    if (W.Goes < -150. && To > 0. && From < Clear && bOnLine) bFree = false;        // it comes
                    if (bOnLine && To > Near - Me.Half.X && From < Past) bFree = false;
                    // What stands between here and that line, before the car we go round.
                    if (To > -Me.Half.X * .5 && From < Near - 20. && W.Aside + W.Wide > FMath::Min(0., S) - Me.Half.Y && W.Aside - W.Wide < FMath::Max(0., S) + Me.Half.Y
                        && !(To < Me.Half.X && FMath::Abs(W.Aside) > FMath::Abs(S) && W.Aside * S < 0.)) bFree = false;
                    if (!bFree) break;
                }
                if (bFree) Gaps.Add({ S, FMath::Abs(S) + (S > 0. ? 150. : 0.) });      // rather over the middle of the road than over the pavement
            }
        }
        Gaps.Sort([](const FGap& A, const FGap& B) { return A.Cost < B.Cost; });

        const FCollisionObjectQueryParams Walls(ECC_WorldStatic);
        FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmPoliceRound), false, &V);
        const FCollisionShape Front = FCollisionShape::MakeBox(FVector(30., Me.Half.Y - 10., 45.));
        const double Ground = Here.Z - double(V.GroundOffset);
        bool bFound = false;
        for (int32 I = 0; I < FMath::Min(Gaps.Num(), 4) && !bFound; ++I)
        {
            const double S = Gaps[I].Aside;
            const FVector P0(Here.X, Here.Y, Ground + 95.), P1 = P0 + R.Way * FMath::Max(Near - Me.Half.X - 100., 100.) + R.Beside * S, P2 = P0 + R.Way * (Far + Me.Half.X + 150.) + R.Beside * S;
            FHitResult Hit;
            const FQuat Turn = R.Way.ToOrientationQuat();
            if (World->SweepSingleByObjectType(Hit, P0, P1, Turn, Walls, Front, Query) || World->SweepSingleByObjectType(Hit, P1, P2, Turn, Walls, Front, Query)) continue;
            if (!V.Surface(P1, Hit) || FMath::Abs(Hit.ImpactPoint.Z - Ground) > 60. || !V.Surface(P2, Hit) || FMath::Abs(Hit.ImpactPoint.Z - Ground) > 80.) continue;
            // From side to side in two bends takes so much of the road; what is missing it goes back.
            const double Circle = double(V.Road.FrontAxle + V.Road.RearAxle) / FMath::Tan(FMath::DegreesToRadians(FMath::Max(double(V.Road.SteeringLock) * .9, 10.))), Wide = FMath::Abs(S);
            const double Needs = FMath::Sqrt(FMath::Max(0., 4. * Circle * Wide - Wide * Wide)) * .95 + 40.;
            const double Missing = FMath::Clamp(Needs - (Near - Me.Half.X), 0., 700.);
            R.Back = Missing > 30. ? Behind(FMath::Max(Missing, 80.)) : 0.;
            R.Line = (Here | R.Beside) + S;
            bFound = true;
        }
        if (!bFound)
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_POLICEROUND no way unit=%s id=%s at=(%.0f,%.0f) for=%s gaps=%d t=%.2f"), *V.GetName(), *V.ModelId, Here.X, Here.Y, *By->GetName(), Gaps.Num(), Now);
            R.RestUntil = Now + 2.;
            return false;
        }
        R.Round = By;
        R.RoundAt = By->GetActorLocation();
        R.Near = (Here | R.Way) + Near;
        R.Far = (Here | R.Way) + Far;
        R.Stage = R.Back > 40. ? FWayRound::Backs : FWayRound::Passes;
        R.BackFrom = Here;
        R.Since = R.StageSince = Now;
        R.HeldSince = -1.;
        R.Again = 0;
        UE_LOG(LogTemp, Display, TEXT("PALM_POLICEROUND begins unit=%s id=%s at=(%.0f,%.0f) round=%s row=%d red=%d room=%.0f aside=%.0f back=%.0f gaps=%d stood=%.1f t=%.2f"), *V.GetName(), *V.ModelId, Here.X, Here.Y, *By->GetName(),
            Many, AtRed(*By) ? 1 : 0, Near - Me.Half.X, R.Line - (Here | R.Beside), R.Back, Gaps.Num(), Now - R.StoodSince, Now);
    }

    const APalmVehicle* const Other = R.Round.Get();
    if (!Other || Now < R.Since || FVector::DistSquared2D(Other->GetActorLocation(), R.RoundAt) > FMath::Square(350.)) return Ends(TEXT("it-drove-off"), 0.);
    if (FVector::DistSquared2D(Here, R.BackFrom) > FMath::Square(R.Far - R.Near + 4000.)) return Ends(TEXT("elsewhere"), 0.);      // somebody has put it there
    if (Now - R.Since > 18.) return Ends(TEXT("too-long"), 4.);
    if (Mine->Pace < 60.f && Now - R.Since > .5) return Ends(TEXT("no-need"), 0.);

    const double Off = R.Line - (Here | R.Beside);
    const float Askew = FMath::FindDeltaAngleDegrees(float(R.Way.Rotation().Yaw), V.GetActorRotation().Yaw);
    if (R.Stage == FWayRound::Backs)
    {
        const double Gone = (R.BackFrom - Here) | Fwd;
        const double For = Now - R.StageSince;
        if (Gone >= R.Back || For > 6. || (For > 1.2 && FMath::Abs(V.Speed) < 15.f)) { R.Stage = FWayRound::Passes; R.StageSince = Now; R.HeldSince = -1.; }
        else
        {
            const float To = Off > 0. ? 1.f : -1.f;
            V.Steering = Askew * To < 25.f ? -.7f * To : 0.f;       // so its nose already swings to the gap
            Want = -280.f;
            for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(World))
            {
                if (!Each.IsValid() || Each->IsHidden()) continue;
                const FVector D = Each->GetActorLocation() - Here;
                const double A = -(D | Fwd) - Me.Half.X;
                if (A > -30. && A < 260. && FMath::Abs(D | FVector(-Fwd.Y, Fwd.X, 0.)) < Me.Half.Y + 40. && FMath::Abs(D.Z) < 250.) { Want = 0.f; break; }
            }
            return true;
        }
    }

    const double At = Here | R.Way;
    if (At - Me.Half.X > R.Far + 20.) return Ends(TEXT("past"), 0.);
    const double Before = R.Near - At - Me.Half.X;
    const double Look = Before > 0. ? FMath::Clamp(Before * .5 + Me.Half.X * .8, 260., 700.) : 650.;
    const float Turn = FMath::FindDeltaAngleDegrees(V.GetActorRotation().Yaw, float((R.Way * Look + R.Beside * Off).Rotation().Yaw));
    V.Steering = FMath::Clamp(Turn / 22.f, -1.f, 1.f);
    Want = FMath::Abs(Off) < 45. && FMath::Abs(Askew) < 8.f ? FMath::Clamp(Mine->Pace, 320.f, 800.f) : 320.f;

    FFrom Then = Me;
    Then.At += Me.Ahead * (FMath::Max(0., double(V.Speed)) * .25 + 60.);
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(World))
    {
        const APalmVehicle* const W = Each.Get();
        if (!W || !Counts(V, *W)) continue;
        const FFrom Box(*W);
        if (Then.Meets(Box, 10.) && !Me.Meets(Box, 10.)) { Want = 0.f; break; }
        // It touches already: on only if that leads away from it.
        if (Me.Meets(Box, 10.) && Then.Meets(Box, 10.) && ((Box.At - Me.At) | Me.Ahead) > Me.Half.X * .5) { Want = 0.f; break; }
    }
    Want = ClipPathClear(V, Want, false);
    if (Want > 0.f || FMath::Abs(V.Speed) > 25.f) R.HeldSince = -1.;
    else if (R.HeldSince < 0.) R.HeldSince = Now;
    else if (Now - R.HeldSince > .6)
    {
        const double Room = R.Again < 3 ? Behind(260.) : 0.;
        if (Room < 60.) return Ends(TEXT("no-room"), 3.);
        ++R.Again;
        R.Back = Room;
        R.BackFrom = Here;
        R.Stage = FWayRound::Backs;
        R.StageSince = Now;
        R.HeldSince = -1.;
    }
    return true;
}
