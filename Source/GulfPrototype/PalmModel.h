#pragma once

#include "CoreMinimal.h"
#include "PalmShopArt.h"

class UMaterialInterface;
class UObject;
class UStaticMesh;
struct FMeshDescription;

// Things made of a few hundred triangles that all wear the one picture of PalmShopArt: plain colours lie in it as ramps from black to the colour and beyond, so every
// corner can have a light of its own, and a whole shop is one mesh.
// A place is given as one sees it who stands before the wall: to his right, up, and out towards him, in cm. In the mesh that is -Y, +Z and +X.
struct FPalmFace { FVector3f P[3]; FVector2f Uv[3]; int32 Slot = 0; };

class FPalmModel
{
public:
    enum ESlot : int32 { Solid, Cut, Lamp, Slots };

    TArray<FPalmFace> Faces;
    /** Where the next pieces go: this much to the right, up and out, and turned about the upright by so many degrees, to the right for whoever looks. */
    FVector Origin = FVector::ZeroVector;
    double Yaw = 0.;
    /** Shaded as under the lamps of a shop, for what shines by itself. Otherwise the light of the street does that, and only the dirt near the ground is laid on. */
    bool bInside = true;

    /** Its corners as one sees them: top left, top right, bottom right, bottom left. */
    void Quad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, EPalmInk Ink, float Light = 1.f, int32 Slot = Solid);
    void Quad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector2f& TopLeft, const FVector2f& LowRight, int32 Slot);
    /** Vary both texture axes at each corner, e.g. a label wrapped around an open centre. */
    void PrintQuad(const FVector& A, const FVector& B, const FVector& C, const FVector& D,
        const FVector2f& Ua, const FVector2f& Ub, const FVector2f& Uc, const FVector2f& Ud, int32 Slot = Solid)
    {
        Corners(A, B, C, D, Ua, Ub, Uc, Ud, Slot);
    }
    void Tri(const FVector& A, const FVector& B, const FVector& C, EPalmInk Ink, float Light = 1.f, int32 Slot = Solid);
    void Box(const FVector& Middle, const FVector& Half, EPalmInk Ink, float Light = 1.f, int32 Slot = Solid);
    /** A picture that looks at the street. Lean: how far its top is behind its foot. Turn as Yaw. Left and Right: which part of it. */
    void Picture(const FVector& Middle, double HalfWide, double HalfHigh, EPalmPic Kind, int32 Index, int32 Slot = Cut, double Lean = 0., double Turn = 0., float Left = 0.f, float Right = 1.f, float Top = 0.f, float Low = 1.f);
    /** A box with a picture on its front. */
    void Pack(const FVector& Middle, const FVector& Half, EPalmPic Kind, int32 Index, EPalmInk Sides, float Left = 0.f, float Right = 1.f, float Top = 0.f, float Low = 1.f, int32 Slot = Solid);
    /** A pattern laid again and again on an upright board; Size: how wide one piece of it is. */
    void Tiles(double R0, double U0, double R1, double U1, double Out, int32 Pattern, double Size, int32 Slot = Solid);
    void Floor(double R0, double O0, double R1, double O1, double Up, int32 Pattern, double Size);
    /** A box whose front and sides are laid with a picture again and again. */
    void Clad(const FVector& Middle, const FVector& Half, EPalmPic Kind, int32 Index, double Size);
    /** Turned on a lathe: how wide and how high, from the foot up. Shine: how much of a glint it has. */
    void Lathe(const FVector& Foot, TConstArrayView<FVector2f> Outline, int32 Sides, EPalmInk Ink, float Light = 1.f, float Shine = .3f, int32 Slot = Solid);
    /** The same with a picture round its front half, between two heights. */
    void Wrap(const FVector& Foot, double R, double Low, double High, int32 Sides, EPalmPic Kind, int32 Index);
    void Blob(const FVector& Middle, const FVector& Half, int32 Sides, int32 Rings, EPalmInk Ink, float Light = 1.f, float Shine = .15f, int32 Slot = Solid);
    void Pipe(const FVector& From, const FVector& To, double R, EPalmInk Ink, float Light = 1.f, int32 Sides = 5, int32 Slot = Solid);

    /** What stops a body, in the measure of the mesh: boxes along the wall, each as deep and as high as what stands there. From: the first face to look at. What hangs
        higher than a head and what lies flat on the wall or the ground is left out. */
    TArray<FBox> Solids(int32 From = 0) const;

private:
    FVector3f Put(const FVector& At) const;
    float Lit(const FVector& Normal, float Light, float Shine, double Up) const;
    void Corners(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector2f& Ua, const FVector2f& Ub, const FVector2f& Uc, const FVector2f& Ud, int32 Slot);
};

// What the mesh is built from. Making it takes long and may be done in the background.
struct FPalmCast
{
    TSharedPtr<FMeshDescription> Shape;
    TArray<int32> Slots;        // of FPalmModel that are in use; each is a section
    int32 Tris = 0;

    static FPalmCast Of(const FPalmModel& Model);
    /** On the game thread. Skins by slot; Solids: what bodies bump into, if the part that shows it wants that. Whoever asks for it keeps it in a UPROPERTY; null when
        there is nothing in it. */
    UStaticMesh* Mesh(UObject* Outer, TConstArrayView<UMaterialInterface*> Skins, TConstArrayView<FBox> Solids = {}) const;
};
