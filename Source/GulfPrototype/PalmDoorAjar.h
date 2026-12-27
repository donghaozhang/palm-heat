#pragma once

#include "Components/StaticMeshComponent.h"

// How far the door of a car stands open, from 0 to 1, read back from the leaf.
// An ordinary door swings about its post. The coupe's panel slides out on a
// pin and pitches up, as PalmCalimaLift.inl moves it, and its yaw says nothing.
namespace PalmDoorAjar
{
inline double LiftTravel(double Open)
{
    const auto Ease = [Open](double From, double To) { return FMath::SmoothStep(From,To,Open); };
    return 2.6*Ease(0.,.102)+19.*Ease(.083,.335)+77.*Ease(.286,1.);      // centimetres out, then degrees up: it only ever grows
}

inline float Of(const UStaticMeshComponent& Leaf)
{
    static const FName Left(TEXT("CalimaPivotL")), Right(TEXT("CalimaPivotR"));
    if (const USceneComponent* Body = Leaf.GetAttachParent())
        for (const USceneComponent* Pin : Body->GetAttachChildren())
        {
            if (!Pin || (Pin->GetFName()!=Left && Pin->GetFName()!=Right)) continue;
            const FVector Off = Leaf.GetRelativeLocation()-Pin->GetRelativeLocation();
            if (FMath::Abs(Off.Y)>40.) continue;        // the pin of the other door
            const double Pitch = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FMath::Abs(Leaf.GetRelativeRotation().Quaternion().GetAxisX().Z),0.,1.)));
            const double Travel = FMath::Abs(Off.Y)+Pitch;
            double Shut = 0., Wide = 1.;
            for (int32 Halves=0; Halves<14; ++Halves)
            {
                const double Middle = (Shut+Wide)*.5;
                (LiftTravel(Middle)<Travel ? Shut : Wide) = Middle;
            }
            return Travel<.001 ? 0.f : float(Wide);
        }
    return FMath::Abs(float(FRotator::NormalizeAxis(Leaf.GetRelativeRotation().Yaw-180.)))/66.f;
}
}
