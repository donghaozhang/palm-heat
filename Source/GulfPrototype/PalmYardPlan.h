#pragma once

#include "CoreMinimal.h"
#include "PalmYardShape.h"

// An empty lot behind a long wall: a street runs along its front, the wall along its back, and it grows narrower along the street. In cm: S along the street from the wide
// end, D from the street to the wall.
struct FPalmYardLot
{
    double Long = 0., Deep0 = 0., Slope = 0.;       // Slope: how much deeper with every cm along the street
    double Hand = -1.;                              // see FPalmYardShape
    int32 Seed = 1;

    double Deep(double S) const { return Deep0 + Slope * S; }
};

// A pool in the shape of a kidney, round its own middle. M_PalmPool sees to its bottom by the same sum.
struct FPalmYardPool
{
    FVector A = FVector(-330., 0., 330.), B = FVector(330., 30., 300.), C = FVector(0., 120., 300.);        // circles: X, Y and how wide; they melt into each other
    FVector4 Keel = FVector4(70., 134., -450., 350.);       // how deep it is at the one end and at the other, and between which X it goes down
    FVector LampA = FVector(-640., 0., 45.), LampB = FVector(600., 60., 60.);                               // X, Y and how deep they sit in the wall

    double Out(double X, double Y) const;                   // how far outside it that is; less than nothing in the water
    /** Its edge, once round and closed, that much further out. */
    TArray<FVector2D> Rim(double Wider, int32 Many) const;
};

// What is on such a lot. It is cut across into a motel's pool, a painted ball court, a car park, a garden and what is left at the narrow end, as far as there is room.
struct FPalmYardPlan
{
    struct FSolid { FVector Middle, Half; double Yaw = 0.; };                       // stops a body
    struct FPart { FPalmYardShape Large, Fine; TArray<FSolid> Solids; };            // one yard: what one sees from afar, what is there only near by, and what one bumps into
    struct FPlant { FVector At; double Yaw = 0., High = 100.; bool bPalm = false; };
    struct FCar { FVector At; double Yaw = 0.; int32 Which = 0; };
    struct FNet { FVector2D From, To; double Low = 0., High = 0.; };                // wire between posts
    struct FGlow { FVector At, To; uint32 Hex = 0xFFFFFF; double Power = 0., Reach = 0.; };     // a lamp at night, in candela and cm; one that shines all round has To where it is

    TArray<FPart> Parts;
    TArray<FSolid> Solids;                          // of the yard that is being made; then they go to its part
    TArray<FPlant> Plants;
    TArray<FCar> Cars;
    TArray<FNet> Nets;
    TArray<FGlow> Lights;
    FPalmYardPool Basin;
    FVector Pool = FVector::ZeroVector;
    bool bPool = false;
    int32 Yards = 0;

    void Make(const FPalmYardLot& Lot);
};
