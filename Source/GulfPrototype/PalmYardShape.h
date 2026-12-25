#pragma once

#include "CoreMinimal.h"

class UMaterialInterface;
class UObject;
class UStaticMesh;
struct FMeshDescription;

// What a corner of a yard is made of, as M_PalmYard counts it. Up to Sand it is ground, and the colour is paint on it; after that the thing itself has the colour.
enum class EPalmStuff : uint8 { Wild, Asphalt, Slabs, Gravel, Lawn, Soil, Court, Sand, Plaster, Wood, Enamel, Cloth, Plastic, Lamp, Metal, Leaf };

struct FPalmYardInk
{
    EPalmStuff Stuff = EPalmStuff::Plaster;
    uint32 Hex = 0xFFFFFF;          // as one sees it
    float Thick = 1.f;              // of paint on the ground
    float Dirt = 0.f;               // splashed up where it stands on the ground, or lying along an edge of the ground
};

// Many pieces as one mesh with one paint. A place is given along the street, away from it towards the wall, and up, in cm; the mesh has that as X times Hand, Y and Z.
// Which way round a triangle goes is found from the normals of its corners, so nobody has to mind it.
class FPalmYardShape
{
public:
    struct FCorner { FVector3f At, Normal, Along; FVector2f Lay; uint32 Hex = 0; float Stuff = 0.f, Thick = 1.f, Dirt = 0.f; };
    TArray<FCorner> Corners;
    TArray<int32> Index;

    /** Where the next pieces go, and how far they are turned, from the first way towards the second. */
    FVector Origin = FVector::ZeroVector;
    double Yaw = 0.;
    /** The ground they stand on: near it they are darker and splashed. */
    double Floor = 0.;
    /** -1 when the wall is on the right of whoever goes along the street, 1 when it is on his left. */
    double Hand = -1.;

    int32 Tris() const { return Index.Num() / 3; }
    void Move(const FVector& To, double Turn = 0.) { Origin = To; Yaw = Turn; }

    /** Its corners as one sees them: top left, top right, bottom right, bottom left. */
    void Quad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FPalmYardInk& Ink);
    /** The same, seen from both sides; what does not stand upright gets the light of the sky on both. */
    void Sheet(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FPalmYardInk& Ink);
    void Leaf(const FVector& A, const FVector& B, const FVector& C, const FPalmYardInk& Ink);
    /** A block with rounded edges. X, Y and Z: its own ways, each as long as one. */
    void Block(const FVector& Middle, const FVector& X, const FVector& Y, const FVector& Z, const FVector& Half, const FPalmYardInk& Ink, double Bevel = 1.);
    void Box(const FVector& Middle, const FVector& Half, const FPalmYardInk& Ink, double Bevel = 1.) { Block(Middle, FVector(1., 0., 0.), FVector(0., 1., 0.), FVector(0., 0., 1.), Half, Ink, Bevel); }
    /** From here to there, so thick; Up says where its height goes. */
    void Beam(const FVector& From, const FVector& To, double HalfWide, double HalfHigh, const FPalmYardInk& Ink, double Bevel = .6, const FVector& Up = FVector(0., 0., 1.));
    void Pipe(const FVector& From, const FVector& To, double R0, double R1, int32 Sides, const FPalmYardInk& Ink, bool bCaps = true);
    /** Through all of them, bent. */
    void Tube(TConstArrayView<FVector> Way, double R, int32 Sides, const FPalmYardInk& Ink);
    /** Turned on a lathe: how wide and how high, from the foot up. */
    void Lathe(const FVector& Foot, TConstArrayView<FVector2D> Outline, int32 Sides, const FPalmYardInk& Ink);
    void Hoop(const FVector& Middle, const FVector& Axis, double Wide, double R, int32 Around, int32 Sides, const FPalmYardInk& Ink);
    void Ball(const FVector& Middle, const FVector& Half, int32 Sides, int32 Rings, const FPalmYardInk& Ink);

    // On the ground, seen from above. Z: how high it lies.
    void Patch(TConstArrayView<FVector2D> Round, double Z, const FPalmYardInk& Ink);                  // bulges everywhere
    void Band(TConstArrayView<FVector2D> One, TConstArrayView<FVector2D> Other, double Z, const FPalmYardInk& Ink);
    void Arc(const FVector2D& Middle, double R0, double R1, double From, double To, double Z, const FPalmYardInk& Ink, int32 Steps = 0);      // degrees
    void Line(const FVector2D& From, const FVector2D& To, double Wide, double Z, const FPalmYardInk& Ink);
    /** Between S0 and S1, from Near(S) to Far(S); along its edges, so far in, lies what nobody sweeps. */
    void Field(double S0, double S1, TFunctionRef<double(double)> Near, TFunctionRef<double(double)> Far, double Z, const FPalmYardInk& Ink, double Edge = 70., double Step = 400.);
    /** What stands up along a way, from Low to High, seen from its right-hand side. */
    void Skirt(TConstArrayView<FVector2D> Way, double Low, double High, const FPalmYardInk& Ink, bool bClosed = false);

private:
    FVector Place(const FVector& P) const;
    FVector Turned(const FVector& V) const;
    int32 Corner(const FVector& At, const FVector& Normal, const FVector& Along, const FPalmYardInk& Ink);
    void Tri(int32 A, int32 B, int32 C);
    void Next() { Shift.X = FMath::Fmod(Shift.X + 377.3, 4096.); Shift.Y = FMath::Fmod(Shift.Y + 151.7, 4096.); }

    FVector2D Shift = FVector2D(0., 0.);        // each piece has another part of the pictures
};

// What the mesh is built from. Making it takes long and may be done in the background.
struct FPalmYardCast
{
    TSharedPtr<FMeshDescription> Shape;
    int32 Tris = 0;

    /** bSquares: for the plain paint of the game, which knows one picture of squares and no stuff. */
    static FPalmYardCast Of(const FPalmYardShape& From, bool bSquares);
    /** The same in pieces of so many triangles at the most, so that none takes a frame for itself. */
    static TArray<FPalmYardCast> Pieces(const FPalmYardShape& From, bool bSquares, int32 Most);
    /** The colour of a square of that picture. */
    static FColor Square(int32 I);
    struct FSolid { FVector Middle, Half; double Yaw = 0.; };       // in the measure of the mesh
    /** On the game thread. Solids: what bodies bump into. Whoever asks for it keeps it in a UPROPERTY; null when there is nothing in it. */
    UStaticMesh* Mesh(UObject* Outer, UMaterialInterface* Skin, TConstArrayView<FSolid> Solids = {}) const;
};
