#include "PalmSquadCover.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"

#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<int32> CVarSquadCover(TEXT("palm.Squad.Cover"), 1, TEXT("0: the police do not hide behind cars and never reload"));

// The body of a car seen from above, in its own axes.
struct FBody
{
    FVector At, Ahead, Aside;
    FVector2D Half;

    explicit FBody(const APalmVehicle& Car)
    {
        const UBoxComponent* const Box = Cast<UBoxComponent>(Car.GetRootComponent());
        const FVector Size = Box ? Box->GetScaledBoxExtent() : Car.GetHullExtentOld();
        At = Car.GetActorLocation();
        Ahead = Car.GetActorForwardVector().GetSafeNormal2D();
        Aside = FVector(-Ahead.Y, Ahead.X, 0.);
        Half = FVector2D(Size.X, Size.Y);
    }
    FVector2D In(const FVector& P) const { return FVector2D((P - At) | Ahead, (P - At) | Aside); }
    FVector Out(double X, double Y) const { return At + Ahead * X + Aside * Y; }
    /** The straight line from A to B passes over it, or nearer to it than Room. */
    bool Between(const FVector2D& A, const FVector2D& B, double Room) const
    {
        double In = 0., Away = 1.;
        for (int32 K = 0; K < 2; ++K)
        {
            const double Wide = Half[K] + Room, D = B[K] - A[K];
            if (FMath::Abs(D) < 1.e-6) { if (FMath::Abs(A[K]) >= Wide) return false; continue; }
            const double T0 = (-Wide - A[K]) / D, T1 = (Wide - A[K]) / D;
            In = FMath::Max(In, FMath::Min(T0, T1));
            Away = FMath::Min(Away, FMath::Max(T0, T1));
        }
        return In < Away;
    }
};

bool Stands(const APalmVehicle& Car) { return Car.GetVehicleKind() == EPalmVehicleKind::Car && !Car.IsHidden() && Car.GetSpeedKmh() < 3.6f; }
}

bool PalmSquadCover::On() { return CVarSquadCover.GetValueOnGameThread() != 0; }

void PalmSquadCover::Find(const UWorld& World, const FVector& Him, const FVector& Near, const FVector& From, double Reach, TArray<FPalmCover>& Out)
{
    Out.Reset();
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(&World))
    {
        APalmVehicle* const Car = Each.Get();
        // Whoever only waits in the traffic drives on in a moment.
        if (!Car || !Stands(*Car) || Car->IsInTraffic() || Car->GetDriverCharacter() || Car->IsBoarding()) continue;
        const FVector At = Car->GetActorLocation();
        if (FVector::DistSquared2D(At, Near) > FMath::Square(Reach + 300.) || FMath::Abs(At.Z - From.Z) > 180.) continue;
        const FBody Body(*Car);
        const FVector2D His = Body.In(Him);
        // The two sides away from him, each with its two ends. Which of them hide a man and let him step out depends on how the car stands to him.
        const double Side = His.Y > 0. ? -1. : 1., Tail = His.X > 0. ? -1. : 1.;
        const double End = Body.Half.X + 48., Flank = Body.Half.Y + 48.;
        const struct { FVector2D Duck, Peek; } Ways[] = {
            {{Body.Half.X - 45., Side * Flank}, {End + 10., Side * Flank}}, {{Body.Half.X - 150., Side * Flank}, {End + 10., Side * Flank}},
            {{45. - Body.Half.X, Side * Flank}, {-End - 10., Side * Flank}}, {{150. - Body.Half.X, Side * Flank}, {-End - 10., Side * Flank}},
            {{Tail * End, Body.Half.Y - 30.}, {Tail * End, Flank + 10.}}, {{Tail * End, 30. - Body.Half.Y}, {Tail * End, -Flank - 10.}} };
        for (const auto& [Duck, Peek] : Ways)
        {
            if (!Body.Between(Duck, His, -8.) || Body.Between(Peek, His, 6.)) continue;
            FPalmCover One;
            One.Duck = Body.Out(Duck.X, Duck.Y);
            One.Peek = Body.Out(Peek.X, Peek.Y);
            One.Duck.Z = One.Peek.Z = From.Z;
            One.Behind = Car;
            const double Away = FVector::Dist2D(One.Duck, Him), Aside = FVector::Dist2D(One.Duck, Near);
            if (Away < 700. || Away > 3500. || Aside > Reach) continue;
            One.Score = Aside + .35 * FVector::Dist2D(One.Duck, From) - (Car->GetDisplayName().StartsWith(TEXT("Police")) ? 200. : 0.);
            Out.Add(One);
        }
    }
    Out.Sort([](const FPalmCover& A, const FPalmCover& B) { return A.Score < B.Score; });
    if (Out.Num() > 3) Out.SetNum(3);
}

bool PalmSquadCover::Holds(const FPalmCover& Cover, const FVector& Him)
{
    const APalmVehicle* const Car = Cast<APalmVehicle>(Cover.Behind.Get());
    if (!Car || !Stands(*Car)) return false;
    const FBody Body(*Car);
    const FVector2D His = Body.In(Him), Duck = Body.In(Cover.Duck);
    return FMath::Abs(Duck.X) < Body.Half.X + 90. && FMath::Abs(Duck.Y) < Body.Half.Y + 90. && Body.Between(Duck, His, 0.);
}

bool PalmSquadCover::IsCar(const UWorld& World, const FVector& Place)
{
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(&World))
    {
        const APalmVehicle* const Car = Each.Get();
        if (!Car || Car->IsHidden() || Car->GetSpeedKmh() > 9.f || FVector::DistSquared2D(Car->GetActorLocation(), Place) > FMath::Square(900.) || FMath::Abs(Car->GetActorLocation().Z - Place.Z) > 250.) continue;
        const FBody Body(*Car);
        const FVector2D In = Body.In(Place);
        if (FMath::Abs(In.X) < Body.Half.X + 45. && FMath::Abs(In.Y) < Body.Half.Y + 45.) return true;
    }
    return false;
}
