// Included beside the trim uploader. The table refers to triangles, not
// vertices. A vertex can belong to both sides of a pivot after welding.
#include "PalmMantisParts.h"
#include "PalmMantisRig.h"

namespace PalmMantisCast
{
using FMesh = PalmCarShapes::FPart;
using FSet = FPalmMantisParts;

static void Copy(const FMesh& From, FMesh& To, TArray<int32>& Used, int32 Triangle, int32 Slot = 0)
{
    for (int32 J = 0; J != 3; ++J)
    {
        const int32 V = From.Tris[Slot][Triangle * 3 + J];
        if (Used[V] == INDEX_NONE) Used[V] = To.Corners.Add(From.Corners[V]);
        To.Tris[Slot].Add(uint32(Used[V]));
    }
}

static bool Articulate(UObject* Owner, const FMesh* Near, const FMesh* Far, uint32 Check,
                       UMaterialInterface* Metal, FSet& Result, UMaterialInterface* Badge = nullptr)
{
    if (Check != PalmMantisRig::Model) return false;
    FMesh Lod[2][FSet::Count];
    for (int32 Level = 0; Level < 2; ++Level)
    {
        const FMesh* Source = Level ? Far : Near;
        for (int32 End = 0; End < 2; ++End)
        {
            const FMesh& Skin = Source[End];
            const auto& Plate = PalmMantisRig::Plates[Level*2+End];
            if (Skin.Tris[0].Num() < Plate.Trim*3) return false;
            TArray<int32> Map[3];
            for (auto& Used : Map) Used.Init(INDEX_NONE, Skin.Corners.Num());
            for (int32 I=0; I<Skin.Tris[0].Num()/3; ++I)
            {
                bool Top = I>=Plate.Crown && I<Plate.Trim;
                if (I>=Plate.Trim)
                {
                    // The livery pass also places the inspection strips high on the turret.
                    Top = Skin.Corners[Skin.Tris[0][I*3]].P.Z > 171.;
                }
                const bool Barrel = I>=Plate.BarrelStart && I<Plate.BarrelStop;
                const int32 Part = Barrel ? int32(FSet::Tube) : (Top ? FSet::Tower : FSet::Hull) + End;
                Copy(Skin, Lod[Level][Part], Map[Barrel ? 2 : Top ? 1 : 0], I);
            }

            // Independent skirt UVs follow the hull, never the turret.
            if (Badge)
                for (int32 I=0; I<Skin.Tris[1].Num()/3; ++I)
                    Copy(Skin, Lod[Level][FSet::Hull+End], Map[0], I, 1);

            const FMesh& Chain = Source[2+End];
            const auto& Runs = PalmMantisRig::Tracks[Level*2+End];
            if (Chain.Tris[0].Num() != Runs.Side*6 || Runs.Links>Runs.Side) return false;
            TArray<int32> Fixed, WheelMap;
            Fixed.Init(INDEX_NONE, Chain.Corners.Num());
            for (int32 Hand=0; Hand<2; ++Hand)
            {
                int32 Cursor = 0;
                const int32 First = Hand*Runs.Side;
                const auto FixedTo = [&](int32 Last)
                {
                    for (; Cursor<Last; ++Cursor) Copy(Chain,Lod[Level][FSet::Belt],Fixed,First+Cursor);
                };
                for (int32 I=0; I<4; ++I)
                {
                    const int32 Begin = Runs.Wheels[2*I], Finish = Runs.Wheels[2*I+1];
                    if (Begin<Cursor || Finish<=Begin || Finish>Runs.Links) return false;
                    FixedTo(Begin);
                    WheelMap.Init(INDEX_NONE, Chain.Corners.Num());
                    FMesh& Wheel = Lod[Level][FSet::Wheel+End*8+Hand*4+I];
                    for (; Cursor<Finish; ++Cursor) Copy(Chain,Wheel,WheelMap,First+Cursor);
                }
                FixedTo(Runs.Links); // shoes following this span become moving instances
            }
        }
    }
    for (int32 I=0; I<FSet::Count; ++I)
    {
        if (Lod[0][I].Corners.IsEmpty() || Lod[1][I].Corners.IsEmpty()) return false;
        auto* Print = Badge && !Lod[0][I].Tris[1].IsEmpty() ? Badge : Metal;
        UStaticMesh* Part = PalmCarSkin::Mould(Owner,Lod[0][I],FSet::Pivot(I),Metal,Print,false,&Lod[1][I]);
        if (!Part) return false;
        Result.Mesh[I].Reset(Part);
    }
    return Result.Ready();
}
}
