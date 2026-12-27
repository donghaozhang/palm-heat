#pragma once

#include "CoreMinimal.h"

class UMaterialInterface;

// The cabin of the Calima R seen from close by: hide with a grain, quilted cloth, carpet, woven carbon, lit instruments, and seams, vents, switches, grilles and mats that
// lie on what is there. PalmCalima reads the car on a worker and calls Regroup for each part before its mesh is described; Dress puts the materials on afterwards.
// The pictures and the small parts are in Resources/PalmDetail/Cabin. Without them, or with palm.CarCabin 0, the car stays as it was.
namespace PalmCabin
{
struct FCorner
{
    float X[12];        // where, normal, tangent, the sign of the other tangent, u and v
};

struct FPiece
{
    uint32 Finish = 0;
    TArray<FCorner> Corners;
    TArray<uint16> Indices[3];
};

/** On a worker. False: nothing of this part belongs to the cabin. */
bool Fit(TArray<FPiece>& Pieces, const FVector& Pivot);
/** Whether Fit has anything to do for the part that hangs there. */
bool Wants(const FVector& Pivot);

template <typename TSection>
void Regroup(TArray<TSection>& Groups, TArray<int32>& Slots, const FVector& Pivot)
{
    using FPoint = std::remove_reference_t<decltype(Groups[0].Corners[0])>;
    static_assert(sizeof(FPoint) == sizeof(FCorner) && UE_ARRAY_COUNT(Groups[0].Indices) == 3);
    if (!Wants(Pivot)) return;
    TArray<FPiece> Pieces;
    Pieces.SetNum(Groups.Num());
    for (int32 I = 0; I < Groups.Num(); ++I)
    {
        Pieces[I].Finish = Groups[I].Finish;
        Pieces[I].Corners.Append(reinterpret_cast<const FCorner*>(Groups[I].Corners.GetData()), Groups[I].Corners.Num());
        for (int32 L = 0; L < 3; ++L) Pieces[I].Indices[L] = Groups[I].Indices[L];
    }
    if (!Fit(Pieces, Pivot)) return;
    Groups.Reset();
    Groups.SetNum(Pieces.Num());
    Slots.Reset();
    for (int32 I = 0; I < Pieces.Num(); ++I)
    {
        Groups[I].Finish = Pieces[I].Finish;
        Groups[I].Corners.Append(reinterpret_cast<const FPoint*>(Pieces[I].Corners.GetData()), Pieces[I].Corners.Num());
        for (int32 L = 0; L < 3; ++L) Groups[I].Indices[L] = MoveTemp(Pieces[I].Indices[L]);
        Slots.Add(int32(Pieces[I].Finish));
    }
}

/** On the game's thread, when the materials of the car are made. Materials: by the number of the finish, 29 of them. */
void Dress(UObject* Owner, TArrayView<UMaterialInterface*> Materials);
}
