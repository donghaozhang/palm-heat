#pragma once

#include "CoreMinimal.h"

class UDecalComponent;
class UMaterialInstanceDynamic;
class UWorld;

/**
 * The track of a tyre in the water of a street: a flat dull band where it has pressed the water aside, and where water stands a thin ridge along both sides of it. Then the
 * water comes back from both sides, sooner where it is deep and while it rains (FPalmTyreDepth::Closes).
 * It lies there instead of the lanes of FPalmSkid and of the pale foam (FPalmTyreWater::Foam): behind one wheel there is one track.
 * The band changes only how rough the road is, so the lines painted on it and what is mirrored beside it stay as they are. The ridges have slopes of their own and catch the lamps.
 * The strips are a fixed number. Only his own car may take one that is still open.
 */
struct FPalmTyreWake
{
    static constexpr int32 Most = 52, Theirs = 24;          // of all; of the cars that somebody else drives
    static constexpr int32 Across = 128, Along = 256;       // dots of a picture; two of them lie side by side: how the track goes on, and how it begins

    struct FPictures { TArray<FColor> Band, Water, Slopes; };
    /** On any thread. */
    static void Paint(FPictures& Out);
    /** Hangs up all strips, not to be seen yet. False: there is no material for the band, and the tracks stay as they were. */
    bool Hang(UWorld& World, const FPictures& Of);

    /** Once a frame for a wheel that leaves a track. IsRoad is asked where a strip begins. */
    void Roll(uint64 Wheel, const FVector& Ground, const FVector& Up, const FVector& Moves, float Track, float Ridge, float Closes, bool bHis, double Now, float Dt, TFunctionRef<bool()> IsRoad);
    /** Once a frame: the water comes back. */
    void Close(double Now, float Dt);
    void Sweep();

    bool IsReady() const { return Strips.Num() > 0; }
    bool HasRidges() const { return bRidges; }
    int32 Open = 0, Laid = 0;                   // now; since the start

private:
    struct FStrip
    {
        TWeakObjectPtr<UDecalComponent> Decal[2];           // the band, the ridges
        TWeakObjectPtr<UMaterialInstanceDynamic> Look[2];
        FVector From = FVector::ZeroVector, To = FVector::ZeroVector, Up = FVector::UpVector;
        double Seen = -100.;                    // when the wheel was there last
        uint64 Wheel = 0;
        float Track = 0.f, Ridge = 0.f, Closes = 3.f, Gone = 0.f, Shown = -1.f;         // Gone: 1 when the water has closed
        bool bOpen = false, bHis = false;
    };
    struct FLine
    {
        FVector From = FVector::ZeroVector, To = FVector::ZeroVector;
        double Seen = -10., Run = 0.;           // Run: how far it had gone where this strip begins
        int32 Strip = INDEX_NONE;
    };
    TArray<FStrip> Strips;
    TMap<uint64, FLine> Lines;
    bool bRidges = false;

    int32 Take(bool bHis) const;
    void Lay(FStrip& Strip) const;
    void Dress(FStrip& Strip, float Is) const;
    static void Hide(FStrip& Strip);
};
