// Read external mesh bundles into the same physical surface as the range.
// Image decode, mip chains and vertex instances stay off the game thread.
// Included once after PalmRangeSurface.inl.
#include "Async/Async.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Serialization/MemoryReader.h"
#include "StaticMeshAttributes.h"

namespace PalmFurniture
{
struct FKit
{
    FPalmCast Geometry;
    PalmPicture::FSizes Chain[3];

    bool Map(const uint8* Source, uint32 Count, int32 Channel)
    {
        FImage File;
        if (!FImageUtils::DecompressImage(Source, Count, File) ||
            File.SizeX != File.SizeY || (File.SizeX != 1024 && File.SizeX != 512) || File.NumSlices != 1) return false;
        // Small things carry half-size maps: a quarter of the memory.
        const int32 Side = File.SizeX;
        if (File.Format != ERawImageFormat::BGRA8)
            File.ChangeFormat(ERawImageFormat::BGRA8, File.GammaSpace);
        if (File.Format != ERawImageFormat::BGRA8 || File.AsBGRA8().Num() != Side*Side) return false;
        TArray<FColor> Dots;
        Dots.Append(File.AsBGRA8().GetData(), Side*Side);
        // V increases down the image. glTF normals point up in green.
        if (Channel == 1)
            for (FColor& C : Dots) C.G = 255-C.G;
        // ARM to the city's metal / occlusion / unused / gloss convention.
        if (Channel == 2)
            for (FColor& C : Dots) C = FColor(C.B,C.R,0,255-C.G);
        PalmPicture::Shrink(MoveTemp(Dots),Side,Side,
            Channel ? PalmPicture::EUse::Data : PalmPicture::EUse::Colour, Chain[Channel]);
        return Chain[Channel].Mips.Num() == (Side == 1024 ? 11 : 10);
    }

    bool Open(const TCHAR* Name)
    {
        const FString Path = FPaths::ProjectDir()/TEXT("Resources/PalmDetail/Arcade")/(FString(Name)+TEXT(".phm"));
        if (!FPaths::FileExists(Path)) return false;
        const int64 Size = IFileManager::Get().FileSize(*Path);
        if (Size < 28 || Size > 17*1024*1024) return false;
        TArray<uint8> Buf;
        if (!FFileHelper::LoadFileToArray(Buf,*Path) || Buf.Num()!=Size) return false;
        FMemoryReader In(Buf);
        uint32 Magic=0,CRC=0,Points=0,Indices=0,Bytes[3]{};
        In << Magic << CRC << Points << Indices << Bytes[0] << Bytes[1] << Bytes[2];
        if (Magic != 0x314D4850u || CRC != FCrc::MemCrc32(Buf.GetData()+8,Buf.Num()-8) ||
            !Points || Points>=65536 || !Indices || Indices>300000 || Indices%3) return false;
        for (uint32 B : Bytes) if (B<4 || B>=4194304) return false;
        if (28+48*Points+4*Indices+Bytes[0]+Bytes[1]+Bytes[2] != Size) return false;

        FMeshDescription& Mesh = *(Geometry.Shape = MakeShared<FMeshDescription>());
        FStaticMeshAttributes Attributes(Mesh);
        Attributes.Register();
        auto UV = Attributes.GetVertexInstanceUVs();
        UV.SetNumChannels(1);
        auto Pos = Attributes.GetVertexPositions();
        auto N = Attributes.GetVertexInstanceNormals();
        auto T = Attributes.GetVertexInstanceTangents();
        auto Sign = Attributes.GetVertexInstanceBinormalSigns();
        auto Colour = Attributes.GetVertexInstanceColors();
        Mesh.ReserveNewVertices(Points);
        Mesh.ReserveNewVertexInstances(Points);
        Mesh.ReserveNewTriangles(Indices/3);
        const FPolygonGroupID Group = Mesh.CreatePolygonGroup();
        Attributes.GetPolygonGroupMaterialSlotNames()[Group] = FName(TEXT("S0"));
        Geometry.Slots.Add(0);
        TArray<FVertexInstanceID> V;
        V.Reserve(Points);
        for (uint32 I=0; I<Points; ++I)
        {
            float P[12];
            for (float& Q : P)
            {
                In << Q;
                if (!FMath::IsFinite(Q) || FMath::Abs(Q)>1000.f) return false;
            }
            const FVector3f Normal(P[3],P[4],P[5]), Tangent(P[6],P[7],P[8]);
            if (!Normal.IsNormalized() || !Tangent.IsNormalized() ||
                FMath::Abs(Normal | Tangent)>.001f || FMath::Abs(P[9])!=1.f) return false;
            const FVertexID Id = Mesh.CreateVertex();
            Pos[Id] = FVector3f(P[0],P[1],P[2]);
            const FVertexInstanceID Corner = Mesh.CreateVertexInstance(Id);
            V.Add(Corner);
            N[Corner] = Normal;
            T[Corner] = Tangent;
            Sign[Corner] = P[9];
            UV.Set(Corner,0,FVector2f(P[10],P[11]));
            Colour[Corner] = FVector4f(1.f,1.f,1.f,1.f);
        }
        for (uint32 I=0; I<Indices; I+=3)
        {
            uint32 A,B,C;
            In << A << B << C;
            if (A>=Points || B>=Points || C>=Points || A==B || B==C || C==A) return false;
            const FVertexInstanceID Corners[]{V[A],V[B],V[C]};
            Mesh.CreateTriangle(Group, MakeArrayView(Corners));
            ++Geometry.Tris;
        }
        if (In.IsError()) return false;
        const uint8* Image = Buf.GetData()+In.Tell();
        for (int32 K=0; K<3; ++K)
        {
            if (!Map(Image,Bytes[K],K)) return false;
            Image+=Bytes[K];
        }
        return true;
    }

    UStaticMesh* Make(UObject* Owner, TConstArrayView<FBox> Collision) const
    {
        check(IsInGameThread());
        auto* D = PalmPicture::Make(Chain[0]);
        auto* N = PalmPicture::Make(Chain[1]);
        auto* A = PalmPicture::Make(Chain[2]);
        if (!D || !N || !A) return nullptr;
        UMaterialInterface* const Material = PalmRangeSurface::Skin(Owner,D,N,A);
        if (!Material) return nullptr;
        UMaterialInterface* Slots[]{Material};
        return Geometry.Mesh(Owner, MakeArrayView(Slots), Collision);
    }
};

TFuture<TSharedPtr<FKit>> Start(const TCHAR* Key)
{
    return Async(EAsyncExecution::ThreadPool,[Name=FString(Key)]() -> TSharedPtr<FKit>
    {
        TSharedPtr<FKit> Kit = MakeShared<FKit>();
        return Kit->Open(*Name) ? Kit : nullptr;
    });
}
}
