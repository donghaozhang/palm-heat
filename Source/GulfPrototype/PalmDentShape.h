#pragma once

#include "CoreMinimal.h"

/** One place where something went into a car, in the space of its model: x ahead, y right, z up from the road. */
struct FPalmDent
{
    enum EKind : uint8 { Crush, Scrape, Hole };
    FVector3f At = FVector3f::ZeroVector;           // the middle of what touched it, where the skin was
    FVector3f In = FVector3f(-1.f, 0.f, 0.f);       // the way it went in: level, of length one
    float Half = 20.f;                              // half as wide as what touched it; of a scrape half its length
    float Low = 0.f, High = 200.f;                  // from where to where that reached up
    float Deep = 0.f;                               // cm
    float Rub = 0.f;                                // what it has done to the paint, 0 to 1
    float Force = 0.f;                              // as the car counts its damage, 0 to 1
    uint8 Kind = Crush;
    uint8 Side = 0;                                 // front, rear, left, right
    uint32 Seed = 0;
};

/**
 * What a blow does to the sheet metal of a car. Plain arithmetic on arrays without anything of the engine, so that it can run beside the game.
 * What touched the car stays as wide as it was and goes in as far as the blow was hard; the sheet is drawn in on both sides of it at a slant, with a crease where that begins and ends. Behind it the
 * metal is squeezed together, so it folds: the wings bulge outwards, the bonnet stands up in a ridge where its front edge was pushed back. A bumper that has lost its hold at one end hangs from the other.
 */
namespace PalmDentShape
{
    enum EPart : uint8 { Shell, Bonnet, Nose, Stern, Lid };                         // Nose, Stern: the bumpers
    enum ESlot : uint8 { Other, Paint, Glass, Lamp, LampGlass, Black, Under };      // what a slot of the mesh is

    struct FVert
    {
        FVector3f P = FVector3f::ZeroVector, N = FVector3f(0.f, 0.f, 1.f), T = FVector3f(1.f, 0.f, 0.f);
        FVector2f Uv[4];
        FColor Ink = FColor(255, 255, 255, 255);
        float Sign = 1.f;
        uint8 Part = Shell;
    };
    struct FTri { int32 V[3]; int32 Slot; };
    struct FSkin
    {
        TArray<FVert> Verts;
        TArray<FTri> Tris;
        TArray<uint8> Slots;            // ESlot of each
        int32 Uvs = 1;
    };
    struct FFrame
    {
        float Nose = 230.f, Tail = -230.f, Half = 90.f, Roof = 140.f;
        float Hinge = 90.f, Lip = 222.f, Belt = 80.f;       // the bonnet: its rear edge, its front edge, how high it begins
        float LidFrom = -160.f, LidZ = 95.f;                // the edge the lid of the boot turns on
        float Bumper[2] = { 25.f, 30.f };                   // how high the lower edges of the bumpers are
        bool bLid = false;
    };

    /** Which of its islands are the bonnet, the bumpers and the lid. Of the body itself, not of its doors. */
    void Sort(FSkin& Skin, FFrame& Frame);

    struct FBend
    {
        FFrame Frame;
        TArray<FPalmDent> Dents;
        float Drop[2] = {};             // how far a bumper hangs, 0 to 1, ahead and behind
        float Loose[2] = { -1.f, -1.f };        // at which end: -1 left, 1 right
        void Settle();                  // once Dents are there
        FVector3f Of(const FVector3f& P, uint8 Part) const;
        /** How long an edge may be here, cm. */
        float Most(const FVector3f& P, uint8 Slot) const;
        /** Red: how far the lacquer has gone here, green: how far down to the steel. Blue: soot and holes. */
        FVector3f Worn(const FVector3f& P, const FVector3f& N) const;
        /** How far this place was pushed, cm. */
        float Pushed(const FVector3f& P) const;

    private:
        static constexpr int32 Steps = 33;
        float Back[Steps] = {}, Lift[Steps] = {};           // of the front edge of the bonnet, from left to right: how far it was pushed back, how high its ridge is
        float LidUp = 0.f, LidSkew = 0.f, Skew = 0.f;       // Skew: which end of the bonnet took the blow, -1 left to 1 right, 0 both
        float RidgeAt(float Y) const { return Frame.Hinge + (Frame.Lip - Frame.Hinge) * FMath::Clamp(.48f - .08f * Skew * Y / FMath::Max(1.f, Frame.Half), .36f, .6f); }
        FVector3f Crushed(const FVector3f& P, uint8 Part) const;
        float Row(const float (&Of)[Steps], float Y) const;
    };

    /** Edges near the dents are halved until they are short enough to fold there. Both triangles of an edge are cut alike, so no gap opens. */
    void Cut(FSkin& Skin, const FBend& Bend);
    float Noise(float X, float Y, float Z);
}
