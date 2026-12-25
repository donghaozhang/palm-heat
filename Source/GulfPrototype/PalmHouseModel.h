#pragma once

#include "CoreMinimal.h"

class UMaterialInterface;
class UObject;
class UStaticMesh;
struct FMeshDescription;

// What is put on the houses is painted with one of these, and that is all a corner of a mesh knows of its paint: M_PalmHouse reads the colour and the kind from the
// corner itself, so that a house with all its balconies is one mesh with one material. Without that material a picture with a square for every ink does it.
namespace PalmHouseInk
{
enum EInk : int32
{
    // Of the scheme a house wears.
    Wall, Shade, Trim, Accent, Second, ClothA, ClothB, Door, PerScheme,
    // The same on all of them. A model turns the ones above into Scheme * PerScheme + ink.
    Schemes = 14, Common = Schemes * PerScheme,
    Concrete = Common, ConcreteDark, Tar, Gravel, Tile, TileDark, Iron, Steel, SteelDark, Galvanised, Rust, Wood, WoodDark, Plank, Glass, GlassBlue, Lit, LitCool, Bulb, Red, Leaf, LeafDark, LeafDry,
    FlowerPink, FlowerRed, FlowerYellow, Pot, White, Cream, Blind, Rubber, Navy, Turquoise, Coral, Sun, TubePink, TubeGreen, TubeBlue,
    RoomLamp, RoomTop, RoomWall, RoomLow, RoomCloth, Inks
};
/** How it is seen on a screen, 0 to 1. */
FLinearColor Seen(int32 Ink);
/** The upper half: how rough, 0 to 15. The lower half: 0 to 7 how dirty, 8 to 11 metal, 12 to 15 a lamp. */
uint8 Kind(int32 Ink);
}

// Pieces of a house out of flat faces with soft edges, a few hundred triangles each. A place is given as one sees it who stands before the wall: to his right, up,
// and out towards him, in cm. Where the wall is, On tells, in the space of the mesh the house is made of.
class FPalmHouseModel
{
public:
    struct FCorner { FVector3f P, N; int32 Ink = 0; };
    struct FSpot
    {
        FVector Foot = FVector::ZeroVector, Right = FVector(0., -1., 0.), Out = FVector(1., 0., 0.);
        FVector At(double R, double U, double O) const { return Foot + Right * R + Out * O + FVector(0., 0., U); }
        FVector Way(double R, double U, double O) const { return Right * R + Out * O + FVector(0., 0., U); }
        FSpot Moved(double R, double U, double O) const { FSpot Is = *this; Is.Foot = At(R, U, O); return Is; }
        /** Turned to the right for whoever looks, by so many degrees. */
        FSpot Turned(double Degrees) const;
    };
    enum EFace : int32 { Front = 1, Left = 2, Right = 4, Top = 8, Low = 16, Back = 32, Sides = Left | Right, Open = 31, All = 63 };

    TArray<FCorner> Corners;
    TArray<int32> Index;        // three a triangle
    TArray<FBox> Solids;        // what stops a look or a bullet, in the space of the mesh
    FSpot On;
    int32 Scheme = 0;

    int32 Tris() const { return Index.Num() / 3; }
    /** Its corners as one sees them, with the clock. */
    void Face(TConstArrayView<FVector> Loop, int32 Ink, TConstArrayView<FVector> Normals = {});
    void Quad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, int32 Ink) { Face({A, B, C, D}, Ink); }
    /** Seen from both sides: cloth and leaves. */
    void Sheet(TConstArrayView<FVector> Loop, int32 Ink, int32 InkBehind = INDEX_NONE);
    /** From R0 to R1, from U0 to U1, from O0 at the wall to O1. Soft: how much of the edges round its front is cut away. */
    void Box(double R0, double R1, double U0, double U1, double O0, double O1, int32 Ink, int32 Faces = Open, double Soft = 0.);
    /** Seen from above: a way from the wall round and back to the wall, each point to the right and out, from his left to his right. */
    void Slab(TConstArrayView<FVector2D> Plan, double U0, double U1, int32 Ink, int32 InkTop, int32 InkLow, double Soft = 0.);
    /** A thin wall along such a way, that much of it on its inner side. */
    void Ribbon(TConstArrayView<FVector2D> Path, double Thick, double U0, double U1, int32 Ink, int32 InkInside, bool bTop = true, bool bLow = false);
    /** Round bar through points right, up, out. */
    void Pipe(TConstArrayView<FVector> Way, double R, int32 Sides, int32 Ink);
    /** Upright bars along a way seen from above, that far apart. */
    void Bars(TConstArrayView<FVector2D> Path, double Step, double U0, double U1, double Half, int32 Ink, double Inset = 0.);
    /** Turned on a lathe: how wide and how high. */
    void Lathe(const FVector& Foot, TConstArrayView<FVector2D> Outline, int32 Sides, int32 Ink);
    /** A frame round an opening in the wall: as wide as Bar and as far out as Deep, edges cut by Soft. Its middle and halves. Foot: where that wall is. */
    void Frame(double R, double U, double HalfWide, double HalfHigh, double Bar, double Deep, int32 Ink, double Soft = 1.5, double Foot = 0.);
    /** A shape cut out of a board: its outline as one sees it, with the clock, right and up. */
    void Board(TConstArrayView<FVector2D> Outline, double O0, double O1, int32 Ink, int32 InkSide, bool bBack = false);
    void Solid(double R0, double R1, double U0, double U1, double O0, double O1);

    /** From the wall out and back with round corners. */
    static TArray<FVector2D> Round(double R0, double R1, double O0, double O1, double Radius, int32 Steps);
    static double Length(TConstArrayView<FVector2D> Path);

private:
    FVector3f Put(const FVector& At) const { return FVector3f(On.At(At.X, At.Y, At.Z)); }
};

// What a mesh is built from. Making it takes long and may be done in the background.
struct FPalmHouseCast
{
    TSharedPtr<FMeshDescription> Shape;
    int32 Tris = 0;

    /** Squares: for the picture of inks instead of M_PalmHouse. */
    static FPalmHouseCast Of(const FPalmHouseModel& Model, bool bSquares);
    /** The same in parts of so many triangles at the most, piece by piece as it was made: a large one would stop the picture when it becomes a mesh. */
    static TArray<FPalmHouseCast> Parts(const FPalmHouseModel& Model, bool bSquares, int32 Most);
    /** On the game thread; null when there is nothing in it. Whoever asks for it keeps it in a UPROPERTY. */
    UStaticMesh* Mesh(UObject* Outer, UMaterialInterface* Skin, TConstArrayView<FBox> Solids = {}) const;
};
