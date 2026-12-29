#include "PalmDoorShot.h"
#include "PalmCarWreck.h"
#include "PalmDent.h"
#include "PalmDoorAjar.h"
#include "PalmDoorShotShape.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

namespace
{
int32 GDoorShots = 1;
FAutoConsoleVariableRef CVarDoorShots(TEXT("palm.DoorShots"), GDoorShots,
    TEXT("1: a bullet stops at the door of a car that stands open. 0: it goes through what of the door is outside the hull, as before."), ECVF_Default);

constexpr float Ajar = .03f;            // two degrees: less than that is a door in its frame
constexpr double Round = 400.;          // half a car and a door that is swung out
constexpr int32 Mark = 0x44530000;      // in Item, which says nothing on a hull: the hit is on a leaf, and which
}

int32 FPalmDoorShot::Leaf(const FHitResult& Hit)
{
    return Hit.Item == Mark + 1 || Hit.Item == Mark + 2 ? Hit.Item - Mark : 0;
}

bool FPalmDoorShot::Trace(const UWorld& World, FHitResult& Hit, const FVector& From, const FVector& To, const FCollisionQueryParams& Params, const FVector* Stands)
{
    const bool bHit = World.LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Params);
    const double Whole = FVector::Dist(From, To);
    if (!GDoorShots || Whole < 1. || (bHit && Hit.bStartPenetrating)) return bHit;
    const FVector Way = (To - From) / Whole;
    double Reach = bHit ? double(Hit.Distance) : Whole;
    APalmVehicle* Best = nullptr;
    UPrimitiveComponent* Hull = nullptr;
    int32 Side = 0;
    FVector Out = FVector::ZeroVector;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(&World))
    {
        APalmVehicle* const Car = Each.Get();
        if (!Car) continue;
        const FVector Off = Car->GetActorLocation() - From;
        const double Along = FVector::DotProduct(Off, Way);
        if (Along < -Round || Along > Reach + Round || Off.SizeSquared() - Along * Along > Round * Round || Car->IsHidden()) continue;
        const FPalmCarMetal Metal = UPalmCarWreck::MetalOf(*Car);
        int32 Shape = INDEX_NONE;
        for (int32 I = 1; I < 3; ++I)
        {
            const UStaticMeshComponent* const Leaf = Metal.Pieces[I];
            if (!Leaf || !Leaf->GetAttachParent() || PalmDoorAjar::Of(*Leaf) < Ajar) continue;
            if (Shape == INDEX_NONE) Shape = PalmDoorShot::Find(TCHAR_TO_ANSI(*Car->GetBodyKey()));
            if (Shape == INDEX_NONE) break;
            const FTransform& Place = Leaf->GetComponentTransform();
            const FVector O = Place.InverseTransformPositionNoScale(From), D = Place.InverseTransformVectorNoScale(Way);
            const float Start[3] = { float(O.X), float(O.Y), float(O.Z) }, Goes[3] = { float(D.X), float(D.Y), float(D.Z) };
            if (Stands)
            {
                const FVector S = Place.InverseTransformPositionNoScale(*Stands);
                const float Him[3] = { float(S.X), float(S.Y), float(S.Z) };
                if (PalmDoorShot::Within(Shape, I == 2, Him) == 2) continue;
            }
            PalmDoorShot::FMeet Met;
            if (!PalmDoorShot::Meet(Shape, I == 2, Start, Goes, float(Reach), Met, UPalmDents::Fallen(*Car, I)) || Met.Far >= Reach) continue;
            Reach = Met.Far; Best = Car; Hull = Metal.Hull; Side = I;
            FVector Face = FVector::ZeroVector;
            Face[Met.Axis] = D[Met.Axis] > 0. ? -1. : 1.;
            Out = Place.TransformVectorNoScale(Face);
        }
    }
    if (!Best) return bHit;
    // It is told as a hit on the hull, so that everybody goes on as with any other shot at this car.
    Hit = FHitResult(Best, Hull, From + Way * Reach, Out);
    Hit.bBlockingHit = true;
    Hit.Item = Mark + Side;
    Hit.TraceStart = From; Hit.TraceEnd = To;
    Hit.Distance = float(Reach); Hit.Time = float(Reach / Whole);
    return true;
}
