#pragma once

#include "Engine/SkeletalMesh.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"

// One shirt of the roster has a vertex on the chest that hangs on the root and
// not on the spine as all its neighbours do: when he sits down or bends, it
// stays behind, and a white thread runs from his collar. Nothing else in any
// figure hangs on the root. So the piece is told to look at the chest where it
// asked for the root. That is done in memory; the asset stays as it is.
namespace PalmStrayThread
{
inline int32 Tie(const USkeletalMesh& Mesh)
{
    static const FName Root(TEXT("root")), Chest(TEXT("spine_04"));
    const FReferenceSkeleton& Bones = Mesh.GetRefSkeleton();
    FSkeletalMeshRenderData* const Data = Mesh.GetResourceForRendering();
    const int32 High = Bones.FindBoneIndex(Chest);
    if (!Data || High<=0 || Bones.GetBoneName(0)!=Root) return 0;
    int32 Tied = 0;
    for (FSkeletalMeshLODRenderData& Level : Data->LODRenderData)
        for (FSkelMeshRenderSection& Piece : Level.RenderSections)
        {
            const int32 Stray = Piece.BoneMap.Find(FBoneIndexType(0));
            if (Stray==INDEX_NONE) continue;
            int32 Near = High;          // from afar he has fewer bones
            while (Near>0 && !Piece.BoneMap.Contains(FBoneIndexType(Near))) Near = Bones.GetParentIndex(Near);
            if (Near<=0) continue;
            Piece.BoneMap[Stray] = FBoneIndexType(Near);        // one number, in its place: whoever draws him just now reads the old one or the new one
            ++Tied;
        }
    return Tied;
}
}
