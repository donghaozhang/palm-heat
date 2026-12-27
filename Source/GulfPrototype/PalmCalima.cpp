#include "PalmCalima.h"

#include "PalmPicture.h"

#include "Async/Async.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "Misc/CommandLine.h"
#include "Misc/Compression.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"

// The credit and build instructions for this CC BY 4.0 adaptation are in docs/calima.zh.md.
// No Fab payloads, external editor plugins or network calls are used by the car.
namespace PalmCalima
{
namespace
{
constexpr int32 Pictures = 10, Finishes = 23, MaxSlots = 29, Depths = 3;
constexpr int64 PackedLimit = 12 * 1024 * 1024, RawLimit = 20 * 1024 * 1024;
FString Path() { return FPaths::ProjectDir()/TEXT("Resources/PalmDetail/Arcade/Calima.phv"); }
FName Label(int32 Index) { return FName(*FString::Printf(TEXT("Calima_%02d"),Index)); }

struct FFinish
{
    uint32 Picture = 255, Bump = 255;
    FLinearColor Colour, Glow;
    float Rough = .5f, Metal = 0.f;
};

struct FSection
{
    uint32 Finish = 0;
    struct FPoint { float X[12]; };
    TArray<FPoint> Corners;
    TArray<uint16> Indices[Depths];
};

struct FPart
{
    FVector Pivot = FVector::ZeroVector;
    TArray<int32> Slots;
    TSharedPtr<FMeshDescription> Shape[Depths];

    void Describe(TConstArrayView<FSection> Groups, int32 L)
    {
        // Lower levels address a subset of the original points. Only allocate referenced vertices.
        FMeshDescription& Model = *(Shape[L]=MakeShared<FMeshDescription>());
        FStaticMeshAttributes Data(Model);
        Data.Register();
        Data.GetVertexInstanceUVs().SetNumChannels(1);
        auto P = Data.GetVertexPositions();
        auto N = Data.GetVertexInstanceNormals();
        auto T = Data.GetVertexInstanceTangents();
        auto H = Data.GetVertexInstanceBinormalSigns();
        auto UV = Data.GetVertexInstanceUVs();
        auto Colours = Data.GetVertexInstanceColors();
        int32 Points=0, Tri=0;
        for (const FSection& S : Groups)
        {
            Points+=FMath::Min(S.Corners.Num(), S.Indices[L].Num());
            Tri+=S.Indices[L].Num()/3;
        }
        Model.ReserveNewVertices(Points);
        Model.ReserveNewVertexInstances(Points);
        Model.ReserveNewTriangles(Tri);
        for (const FSection& S : Groups)
        {
            const auto Group = Model.CreatePolygonGroup();
            Data.GetPolygonGroupMaterialSlotNames()[Group]=Label(S.Finish);
            TArray<FVertexInstanceID> Lookup;
            Lookup.Init(FVertexInstanceID(INDEX_NONE), S.Corners.Num());
            const auto& Index = S.Indices[L];
            for (int32 K=0; K<Index.Num(); K+=3)
            {
                FVertexInstanceID Face[3];
                for (int32 I=0; I<3; ++I)
                {
                    const uint16 Use = Index[K+I];
                    auto& V = Lookup[Use];
                    if (V.GetValue()==INDEX_NONE)
                    {
                        const float* A = S.Corners[Use].X;
                        const auto At = Model.CreateVertex();
                        P[At]=FVector3f(A[0],A[1],A[2]);
                        V=Model.CreateVertexInstance(At);
                        N[V]=FVector3f(A[3],A[4],A[5]);
                        T[V]=FVector3f(A[6],A[7],A[8]);
                        H[V]=A[9];
                        UV.Set(V,0,FVector2f(A[10],A[11]));
                        Colours[V]=FVector4f(1.f,1.f,1.f,1.f);
                    }
                    Face[I]=V;
                }
                Model.CreateTriangle(Group,MakeArrayView(Face));
            }
        }
    }

    bool Read(FMemoryReader& In, int32& Points, int32* Faces)
    {
        float X=0, Y=0, Z=0;
        uint32 Count=0;
        In << X << Y << Z << Count;
        Pivot=FVector(X,Y,Z);
        if (In.IsError() || Pivot.ContainsNaN() || Pivot.GetAbsMax()>300. || !Count || Count>Finishes) return false;
        TArray<FSection> Groups;
        Groups.SetNum(Count);
        for (FSection& S : Groups)
        {
            uint32 Size=0, Use[Depths]{};
            In << S.Finish << Size;
            for (auto& N : Use) In << N;
            if (In.IsError() || (S.Finish>=22 && S.Finish!=28) || Slots.Contains(S.Finish) ||
                Size<3 || Size>65535 || (Points+=int32(Size))>180000) return false;
            Slots.Add(S.Finish);
            S.Corners.SetNumUninitialized(Size);
            In.Serialize(S.Corners.GetData(),sizeof(FSection::FPoint)*Size);
            if (In.IsError()) return false;
            for (const auto& Pt : S.Corners)
            {
                const float* A=Pt.X;
                for (float F : Pt.X)
                    if (!FMath::IsFinite(F) || FMath::Abs(F)>500.f) return false;
                const FVector3f N(A[3],A[4],A[5]), T(A[6],A[7],A[8]);
                if (!N.IsNormalized() || !T.IsNormalized() || FMath::Abs(N|T)>.001f || FMath::Abs(A[9])!=1.f) return false;
            }
            for (int32 L=0; L<Depths; ++L)
            {
                if (!Use[L] || Use[L]%3 || Use[L]>660000 || (Faces[L]+=int32(Use[L]/3))>220000) return false;
                TArray<uint16>& List=S.Indices[L];
                List.SetNumUninitialized(Use[L]);
                In.Serialize(List.GetData(),Use[L]*sizeof(uint16));
                if (In.IsError()) return false;
                for (int32 K=0; K<List.Num(); K+=3)
                {
                    const uint16 A=List[K], B=List[K+1], C=List[K+2];
                    if (A>=Size || B>=Size || C>=Size || A==B || B==C || A==C) return false;
                }
            }
        }
        for (int32 L=0; L<Depths; ++L) Describe(Groups,L);
        return true;
    }

    UStaticMesh* Make(UObject* Owner, UMaterialInterface* const* Surfaces) const
    {
        auto* Mesh=NewObject<UStaticMesh>(Owner,NAME_None,RF_Transient);
        Mesh->bSupportRayTracing=false;
        for (int32 I : Slots)
        {
            auto& Slot=Mesh->GetStaticMaterials().Add_GetRef(FStaticMaterial(Surfaces[I],Label(I)));
            Slot.UVChannelData=FMeshUVChannelInfo(120.f);
        }
        UStaticMesh::FBuildMeshDescriptionsParams Build;
        Build.bMarkPackageDirty=false;
        Build.bFastBuild=true;
        Build.bCommitMeshDescription=false;
        Build.bBuildSimpleCollision=false;
        TArray<const FMeshDescription*> Levels;
        for (const auto& Each : Shape)
        {
            auto& Params=Build.PerLODOverrides.AddDefaulted_GetRef();
            Params.bUseHighPrecisionTangentBasis=true;
            Params.bUseFullPrecisionUVs=true;
            Levels.Add(Each.Get());
        }
        if (!Mesh->BuildFromMeshDescriptions(Levels,Build)) return nullptr;
        const float Span=Mesh->GetBounds().SphereRadius;
        if (auto* Render=Mesh->GetRenderData())
        {
            // Scale by each part's sphere so the doors, tyres and body change together.
            Render->ScreenSize[1].Default=Span/1720.f;
            Render->ScreenSize[2].Default=Span/4280.f;
        }
        return Mesh;
    }
};

struct FKit
{
    FPart Pieces[Parts];
    FFinish Finish[MaxSlots];
    int32 ImageCount = 0;
    PalmPicture::FSizes Images[Pictures], Neutral;
    int32 Points=0, Faces[Depths]{};

    bool Read()
    {
        const int64 Bytes=IFileManager::Get().FileSize(*Path());
        TArray<uint8> Zip, Raw;
        if (Bytes<12 || Bytes>PackedLimit || !FFileHelper::LoadFileToArray(Zip,*Path()) || Zip.Num()!=Bytes) return false;
        FMemoryReader Header(Zip);
        uint32 Magic=0, Length=0, CRC=0;
        Header << Magic << Length << CRC;
        if (Magic!=0x31564850u || Length<400 || Length>RawLimit) return false;
        Raw.SetNumUninitialized(Length);
        if (!FCompression::UncompressMemory(NAME_Zlib,Raw.GetData(),Length,Zip.GetData()+12,Zip.Num()-12) ||
            FCrc::MemCrc32(Raw.GetData(),Length)!=CRC) return false;
        FMemoryReader In(Raw);
        In.Seek(384); // Embedded attribution travels with the mesh.
        uint32 Pics=0, Mats=0, PiecesInFile=0;
        In << Pics << Mats << PiecesInFile;
        if ((Pics!=9 && Pics!=Pictures) || Mats!=Finishes || PiecesInFile!=Parts) return false;
        ImageCount=int32(Pics);
        // Explicitly override the world material's default grain on all painted
        // panels and machined edges. Height/AO UVs otherwise stretch it along
        // the full length of the door at grazing angles.
        TArray<FColor> Plane;
        Plane.Init(FColor(128,128,255,255),16);
        PalmPicture::Shrink(MoveTemp(Plane),4,4,PalmPicture::EUse::Data,Neutral);
        for (int32 J=0; J<ImageCount; ++J)
        {
            uint32 I=0,W=0,H=0;
            In << I << W << H;
            if (In.IsError() || I!=uint32(J) || W<8 || H<8 || W>1024 || H>1024 ||
                !FMath::IsPowerOfTwo(W) || !FMath::IsPowerOfTwo(H) || In.Tell()+W*H*3>Length) return false;
            TArray<FColor> Buffer;
            Buffer.Reserve(W*H);
            const uint8* Pixel=Raw.GetData()+In.Tell();
            for (uint32 K=0; K<W*H; ++K,Pixel+=3)
                Buffer.Emplace(Pixel[0],I>=6 ? 255-Pixel[1] : Pixel[1],Pixel[2],255);
            In.Seek(In.Tell()+W*H*3);
            PalmPicture::Shrink(MoveTemp(Buffer),W,H,I>=6 ? PalmPicture::EUse::Data : PalmPicture::EUse::Colour,Images[I]);
        }
        for (int32 J=0; J<Finishes; ++J)
        {
            uint32 Key=0;
            In << Key;
            if (In.IsError() || Key!=(J==22?28u:uint32(J))) return false;
            FFinish& F=Finish[Key];
            float V[8]{};
            In << F.Picture << F.Bump;
            for (float& A : V)
            {
                In << A;
                if (!FMath::IsFinite(A) || A<0.f || A>2.f) return false;
            }
            if (In.IsError() || F.Picture>=6 || (F.Bump!=255 && (F.Bump<6 || F.Bump>=Pics))) return false;
            F.Colour=FLinearColor(V[0],V[1],V[2],1.f);
            F.Metal=V[3]; F.Rough=V[4];
            F.Glow=FLinearColor(V[5],V[6],V[7],1.f);
        }
        for (FPart& Piece : Pieces)
            if (!Piece.Read(In,Points,Faces)) return false;
        return !In.IsError() && In.Tell()==Length && Faces[0]>Faces[1] && Faces[1]>Faces[2];
    }
};

using FWork = TFuture<TSharedPtr<FKit>>;
FWork Pending;
}

bool Available()
{
    return !FParse::Param(FCommandLine::Get(),TEXT("NoCalima")) && FPaths::FileExists(Path());
}

void Prepare()
{
    check(IsInGameThread());
    if (Pending.IsValid() || !Available()) return;
    Pending=Async(EAsyncExecution::ThreadPool,[]() -> TSharedPtr<FKit>
    {
        TSharedPtr<FKit> Data=MakeShared<FKit>();
        return Data->Read() ? Data : nullptr;
    });
}

bool Assemble(UObject* Owner, FPackage& Out)
{
    check(IsInGameThread());
    const double Begin=FPlatformTime::Seconds();
    Prepare();
    if (!Pending.IsValid()) return false;
    auto Data=Pending.Get();
    Pending=FWork{};
    if (!Data) return false;
    UTexture2D* Tex[Pictures]{};
    auto* Neutral=PalmPicture::Make(Data->Neutral);
    if (!Neutral) return false;
    for (int32 I=0; I<Data->ImageCount; ++I)
        if (!(Tex[I]=PalmPicture::Make(Data->Images[I]))) return false;
    auto* Solid=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/PalmHeat/World/Materials/M_Palm_Solid.M_Palm_Solid"));
    auto* Glass=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/PalmVehicles/Materials/MI_A1_Glass.MI_A1_Glass"));
    if (!Solid || !Glass) return false;
    UMaterialInterface* Materials[MaxSlots]{};
    for (int32 I=0; I<MaxSlots; ++I)
    {
        const FFinish& F=Data->Finish[I];
        if (F.Picture==255) continue;
        if (I==1) { Materials[I]=Glass; continue; }
        auto* Material=UMaterialInstanceDynamic::Create(Solid,Owner);
        if (!Material) return false;
        // The 9-map preview packed the rotor's normal in the colour channel.
        const uint32 Albedo=(I==17 && Data->ImageCount==9) ? 2u : F.Picture;
        Material->SetTextureParameterValue(TEXT("Albedo"),Tex[Albedo]);
        Material->SetTextureParameterValue(TEXT("Normals"),F.Bump==255 ? Neutral : Tex[F.Bump]);
        Material->SetScalarParameterValue(TEXT("Metallic"),F.Metal);
        Material->SetScalarParameterValue(TEXT("Roughness"),F.Rough);
        Material->SetScalarParameterValue(TEXT("UseSurfaceMask"),0.f);
        Material->SetScalarParameterValue(TEXT("Opacity"),1.f);
        Material->SetVectorParameterValue(TEXT("Tint"),F.Colour);
        Material->SetVectorParameterValue(TEXT("Glow"),F.Glow);
        Material->SetVectorParameterValue(TEXT("UVScale"),FLinearColor(1.f,1.f,0.f,0.f));
        Material->SetVectorParameterValue(TEXT("UVOffset"),FLinearColor::Black);
        Materials[I]=Material;
    }
    for (int32 K=0; K<Parts; ++K)
    {
        const FPart& Piece=Data->Pieces[K];
        Out.Hinge[K]=Piece.Pivot;
        if (!(Out.Mesh[K]=Piece.Make(Owner,Materials))) return false;
    }
    UE_LOG(LogTemp,Display,TEXT("PALM_CALIMA ready parts=%d vertices=%d faces=%d,%d,%d wait_ms=%.1f"),
           Parts,Data->Points,Data->Faces[0],Data->Faces[1],Data->Faces[2],(FPlatformTime::Seconds()-Begin)*1000.);
    return true;
}

void Drive(UStaticMeshComponent* Body,TConstArrayView<TObjectPtr<UStaticMeshComponent>> Wheel,
           TConstArrayView<TObjectPtr<UStaticMeshComponent>> Detail,float Steer,bool bStop,bool bRunning)
{
    if (Detail.Num()!=5 || Wheel.Num()!=4) return;
    const FQuat Rest=FRotator(0,180,0).Quaternion();
    // Use the same cockpit angle as the rider hands. Calipers follow jounce and steering, never spin.
    const float Angle=FMath::Clamp(Steer*3.2f,-1.95f,1.95f);
    Detail[0]->SetRelativeRotation(FQuat(FVector(.9238795325,0.,-.3826834324),-double(Angle))*Rest);
    for (int32 K=0; K<4; ++K)
    {
        // The ride can hold a parked steering angle and lean independently
        // from the wheels. Read the actual axle after the suspension step.
        // A spin about that axle must never rotate the brake hardware.
        const FQuat Orientation=Wheel[K]->GetRelativeRotation().Quaternion();
        const FVector Axle=-Orientation.GetRightVector();
        const FQuat Carrier=FQuat::FindBetweenNormals(FVector::RightVector,Axle);
        Detail[K+1]->SetRelativeLocationAndRotation(Wheel[K]->GetRelativeLocation(),Carrier*Rest);
    }
    const auto Light=[Body](int32 Index,const FLinearColor& Signal)
    {
        const int32 Slot=Body->GetMaterialIndex(Label(Index));
        if (Slot!=INDEX_NONE)
            if (auto* Lens=Cast<UMaterialInstanceDynamic>(Body->GetMaterial(Slot)))
                Lens->SetVectorParameterValue(TEXT("Glow"),Signal);
    };
    Light(13,bStop ? FLinearColor(4.5f,.031f,.008f) :
        (bRunning ? FLinearColor(.53f,.006f,.003f) : FLinearColor(.08f,.001f,.001f)));
    Light(14,bRunning ? FLinearColor(1.8f,2.25f,2.74f) : FLinearColor(.16f,.2f,.23f));
}
}
