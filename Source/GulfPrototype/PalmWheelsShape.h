#pragma once

#include "CoreMinimal.h"

// The wheels one sees from near by (PalmWheels.h): their shapes, made of numbers, and the picture each kind wears. The axle lies along Y with the outside at +Y, the middle of
// the wheel is the middle of everything, in centimetres. All of it can be done in the background.
namespace PalmWheelsShape
{
    enum EStyle : int32
    {
        Alloy, Steel, Cover, Rough,                 // the shared fleet
        CentreLock, SweptFive, PhoneDial,            // Scythe, Meteora, Vespera
        EnduranceTen, SprintSix, SlottedDisc,       // Solano, Cinder, Sable
        Styles
    };
    /** What the material does with a piece of it. */
    enum ERole : int32 { Tyre, Spoke, Smear, Plain, Disc };

    struct FSize
    {
        float Tall, Half, Rim;          // of the tyre from its middle: how far to the road, how far to the side; and where the rim ends
        float Pitch;                    // a spoke and the gap beside it, in turns
        float Sag;                      // how far the tyre gives while the car just stands on it
        float Brake;                    // radius of the brake disc
    };
    const FSize& SizeOf(EStyle Style);

    struct FPoint
    {
        FVector3f P = FVector3f::ZeroVector, N = FVector3f::ZeroVector, T = FVector3f::ForwardVector;
        float Hand = 1.f;
        FVector2f Uv = FVector2f::ZeroVector;
        FVector2f More = FVector2f::ZeroVector;     // how much it gives with the tyre, or how hot it gets; how rough
        FVector2f How = FVector2f::ZeroVector;      // its role; how much of the picture goes round once
        FColor Colour = FColor::White;              // the root of its colour, and how metallic
    };
    struct FShape
    {
        TArray<FPoint> Points;
        TArray<int32> Corners;          // three for each triangle
    };

    /** All that turns. bLugs: with those of the coarse tread standing out, as long as the eye can follow them. */
    void Wheel(EStyle Style, bool bFine, FShape& Into, bool bLugs = true);
    /** What holds the disc and does not turn; it sits towards -X. */
    void Caliper(EStyle Style, FShape& Into);

    constexpr int32 Wide = 2048, High = 512;
    /** Red, green: which way it leans; blue: letters, holes, or where there is a spoke; alpha: brighter or darker than the middle. */
    void Picture(EStyle Style, TArray<FColor>& Dots);
    /** The same picture once it has run together all the way round: as long as that one is high, in four rows that are alike. */
    void Ring(const TArray<FColor>& Dots, TArray<FColor>& Into);
    /** What the blur of the spokes has to know of the things behind it. Where: the place of the brake disc on the axle, its radius, how far out goes what holds it; Pads: the colour of that, and how metallic. */
    void Behind(EStyle Style, FLinearColor& Where, FLinearColor& Pads);
}
