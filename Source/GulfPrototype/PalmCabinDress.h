#pragma once

#include "CoreMinimal.h"
#include "PalmCarPaint.h"

class UMaterialInterface;
class UStaticMeshComponent;
class UTexture2D;

// The cabin of the Calima R seen from close by: hide with a grain, quilted cloth, carpet, woven carbon, lit instruments, and seams, vents, switches, grilles and mats that
// lie on what is there. PalmCalima reads the car on a worker and calls Regroup for each part before its mesh is described; Dress puts the materials on afterwards.
// The pictures and the small parts are in Resources/PalmDetail/Cabin. Without them, or with palm.CarCabin 0, the car stays as it was.
// With palm.CarSurface the hides, the quilted middle of the seats, the dashboard, the doors and the tyres have finer pictures, Calima.phb; Tools/Vehicles/calima_finer.py draws them.
// With it come the rubber of its tyres and the black border baked into the edge of its panes (palm.CarSurface), in slots that are there already.
namespace PalmCabin
{
constexpr uint32 TyreWall = 18, TyreTread = 19;         // finishes in the stream of the car
constexpr int32 DoorFinish = 3;                         // the card of a door, which it shares with the dashboard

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
/** Whether there are pictures for its tyres. After the body, which comes first. */
bool Rubber();

template <typename TSection>
void Regroup(TArray<TSection>& Groups, TArray<int32>& Slots, const FVector& Pivot)
{
    using FPoint = std::remove_reference_t<decltype(Groups[0].Corners[0])>;
    static_assert(sizeof(FPoint) == sizeof(FCorner) && UE_ARRAY_COUNT(Groups[0].Indices) == 3);
    bool bWheel = false;
    for (const TSection& Each : Groups) bWheel |= uint32(Each.Finish) == TyreWall;
    if (!Wants(Pivot) && !(bWheel && Rubber())) return;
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
/** After Dress, for the two wheels behind in the place of TyreWall and TyreTread: rubber of their own, so locked ones do not get the look of those in front that roll. Null: they keep what they have. */
UMaterialInterface* RearRubber(uint32 Finish);
/** The rain on the rubber, 0 to 1: as much darker as M_PalmWheel makes that of the other cars. Only with palm.CarSurface. */
void Soak(float Wet);

/** A file of pictures as the graphics card reads them, in Resources/PalmDetail/Cabin. On any thread; null unless all of it is sound. */
struct FPack;
TSharedPtr<FPack, ESPMode::ThreadSafe> Open(const TCHAR* File, int32 Many);
/** On the game's thread. Null: the card cannot take it. */
UTexture2D* Hang(const FPack& Pack, int32 Index, bool bColour);

/** After Dress, for the two doors in the place of DoorFinish: a cloth of their own with palm.CarSurface, the hide of the dashboard without. Null: they keep what they have. */
UMaterialInterface* DoorCard();

/** Once a frame, when the wheels have been turned. Blocks that go by faster than the eye gets pictures would seem to run backwards: their pictures are smeared before that. */
void Roll(TConstArrayView<TObjectPtr<UStaticMeshComponent>> Wheel);
/** Which of the three: from the cm that go by in a frame, blocks being 4 cm apart, and the one that is shown. It takes less to stay than to get there, so nothing flutters. */
constexpr int32 SmearOf(double Step, int32 Now)
{
    return Step > (Now >= 2 ? 1.05 : 1.35) ? 2 : Step > (Now >= 1 ? .58 : .75) ? 1 : 0;
}
}
