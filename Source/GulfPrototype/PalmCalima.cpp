#include "PalmCalima.h"

#include "PalmCityState.h"
#include "PalmCabinDress.h"
#include "PalmPicture.h"

#include "Async/Async.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Materials/Material.h"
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
// Optional EV-only row between the common finishes and the tablet.
// Older PHV1 files (including the first EVs) still have 23 rows.
constexpr uint32 RearPane=22;
// The cockpit extension keeps the same ten maps. Satin trim and lettering
// occupy two formerly unused rows. Old kits still end at glass or paint.
constexpr uint32 Inlay=23,Legend=24,TrimRows=2;
constexpr int64 PackedLimit = 12 * 1024 * 1024, RawLimit = 20 * 1024 * 1024;
// Never derive a path from a user-supplied vehicle name.
constexpr int32 ElectricCount=UE_ARRAY_COUNT(ElectricModels);
int32 KitIndex(const FString& Id)
{
    if (Id.IsEmpty() || Id==TEXT("Calima")) return 0;
    for (int32 I=0; I<ElectricCount; ++I)
        if (Id==ElectricModels[I]) return I+1;
    return INDEX_NONE;
}
FString KitPath(int32 Index)
{
    const TCHAR* Name=Index==0 ? TEXT("Calima") : ElectricModels[Index-1];
    return FPaths::ProjectDir()/TEXT("Resources/PalmDetail/Arcade")/(FString(Name)+TEXT(".phv"));
}
FString TailPath() { return FPaths::ProjectDir()/TEXT("Resources/PalmDetail/Arcade/CalimaTail.pht"); }
FName Label(int32 Index) { return FName(*FString::Printf(TEXT("Calima_%02d"),Index)); }

#include "PalmCalimaSkin.inl"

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

/** Hardware of our own for the body, from Tools/Vehicles/calima_tail.py. Without a sound file the tail stays bare. */
bool ReadTail(TArray<FSection>& Out)
{
    TArray<uint8> Zip, Raw;
    const int64 Bytes=IFileManager::Get().FileSize(*TailPath());
    if (Bytes<12 || Bytes>1024*1024 || !FFileHelper::LoadFileToArray(Zip,*TailPath()) || Zip.Num()!=Bytes) return false;
    FMemoryReader Header(Zip);
    uint32 Magic=0, Length=0, CRC=0, Count=0;
    Header << Magic << Length << CRC;
    if (Magic!=0x31544850u || Length<64 || Length>4*1024*1024) return false;
    Raw.SetNumUninitialized(Length);
    if (!FCompression::UncompressMemory(NAME_Zlib,Raw.GetData(),Length,Zip.GetData()+12,Zip.Num()-12) ||
        FCrc::MemCrc32(Raw.GetData(),Length)!=CRC) return false;
    FMemoryReader In(Raw);
    In << Count;
    if (!Count || Count>8) return false;
    TArray<FSection> Read;
    Read.SetNum(Count);
    for (FSection& S : Read)
    {
        uint32 Size=0, Use[Depths]{};
        In << S.Finish << Size;
        for (auto& N : Use) In << N;
        if (In.IsError() || S.Finish>Blade || Size<3 || Size>20000 || Use[0]>120000 || Use[0]%3 ||
            In.Tell()+int64(Size)*48+int64(Use[0])*2>Length) return false;
        S.Corners.SetNumUninitialized(Size);
        In.Serialize(S.Corners.GetData(),sizeof(FSection::FPoint)*Size);
        for (const auto& Pt : S.Corners) for (float F : Pt.X) if (!FMath::IsFinite(F) || FMath::Abs(F)>500.f) return false;
        TArray<uint16> All;
        All.SetNumUninitialized(Use[0]);
        In.Serialize(All.GetData(),Use[0]*sizeof(uint16));
        for (uint16 I : All) if (I>=Size) return false;
        for (int32 L=0; L<Depths; ++L)
        {
            if (!Use[L] || Use[L]%3 || Use[L]>Use[0]) return false;
            S.Indices[L]=TArray<uint16>(All.GetData(),int32(Use[L]));
        }
    }
    if (In.IsError() || In.Tell()!=Length) return false;
    Out=MoveTemp(Read);
    return true;
}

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

    bool Read(FMemoryReader& In, int32& Points, int32* Faces, TArrayView<FSection> More, bool bCalima, bool bPrivacy, bool bTrim)
    {
        float X=0, Y=0, Z=0;
        uint32 Count=0;
        In << X << Y << Z << Count;
        Pivot=FVector(X,Y,Z);
        if (In.IsError() || Pivot.ContainsNaN() || Pivot.GetAbsMax()>300. || !Count || Count>uint32(Finishes+(bPrivacy?1:0)+(bTrim?TrimRows:0u))) return false;
        TArray<FSection> Groups;
        Groups.SetNum(Count);
        for (FSection& S : Groups)
        {
            uint32 Size=0, Use[Depths]{};
            In << S.Finish << Size;
            for (auto& N : Use) In << N;
            const bool bLocalTrim=bTrim && (S.Finish==Inlay || S.Finish==Legend);
            if (In.IsError() || (S.Finish>=RearPane && S.Finish!=28 && !bLocalTrim &&
                !(bPrivacy && S.Finish==RearPane)) || Slots.Contains(S.Finish) ||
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
        for (FSection& S : More)
        {
            Points+=S.Corners.Num();
            for (int32 L=0; L<Depths; ++L) Faces[L]+=S.Indices[L].Num()/3;
            FSection* Same=Groups.FindByPredicate([&S](const FSection& G) { return G.Finish==S.Finish; });
            if (!Same) { Slots.Add(S.Finish); Groups.Add(MoveTemp(S)); continue; }
            const int32 First=Same->Corners.Num();
            if (First+S.Corners.Num()>65535) return false;
            Same->Corners.Append(S.Corners);
            for (int32 L=0; L<Depths; ++L)
                for (uint16 I : S.Indices[L]) Same->Indices[L].Add(uint16(First+I));
        }
        if (bCalima) PalmCabin::Regroup(Groups,Slots,Pivot);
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
        Build.bAllowCpuAccess=true;          // PalmPaintScar reads its triangles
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
    FPart Pieces[MaxParts];
    int32 PieceCount=Parts;
    FFinish Finish[MaxSlots];
    int32 ImageCount = 0;
    PalmPicture::FSizes Images[Pictures], Neutral, Dust, Gaps;
    int32 Points=0, Faces[Depths]{};
    bool bWantsTail=false, bTail=false;

    bool Read(const FString& File, bool bCalima, bool bAero)
    {
        const int64 Bytes=IFileManager::Get().FileSize(*File);
        TArray<uint8> Zip, Raw;
        if (Bytes<12 || Bytes>PackedLimit || !FFileHelper::LoadFileToArray(Zip,*File) || Zip.Num()!=Bytes) return false;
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
        const bool bTrim=!bCalima && Mats==Finishes+1+TrimRows && Pics==Pictures;
        const bool bPrivacy=!bCalima && (Mats==Finishes+1 || bTrim);
        if ((Pics!=9 && Pics!=Pictures) || (Mats!=Finishes && !bPrivacy)) return false;
        if (PiecesInFile!=Parts && !(bAero && bPrivacy && PiecesInFile==MaxParts)) return false;
        PieceCount=int32(PiecesInFile);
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
        for (uint32 J=0; J<Mats; ++J)
        {
            uint32 Key=0;
            In << Key;
            if (In.IsError() || Key!=(J+1==Mats ? 28u : J)) return false;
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
        TArray<FSection> Tail;
        bTail=bWantsTail && ReadTail(Tail);
        for (int32 K=0; K<PieceCount; ++K)
            if (!Pieces[K].Read(In,Points,Faces,K==0 ? MakeArrayView(Tail) : TArrayView<FSection>(),bCalima,bPrivacy && K==0,bTrim && (K<3 || K==7))) return false;
        if (PieceCount==MaxParts)
        {
            const FVector Lever=Pieces[BladePart].Pivot-Pieces[LinkPart].Pivot;
            if (!Lever.Equals(FVector(-13.25,0.,0.),.01) || !Pieces[BladePart].Slots.Contains(11) ||
                !Pieces[LinkPart].Slots.Contains(10)) return false;
        }
        DrawDust(Dust);
        if (bCalima) DrawGaps(Gaps);
        return !In.IsError() && In.Tell()==Length && Faces[0]>Faces[1] && Faces[1]>Faces[2];
    }
};

using FWork = TFuture<TSharedPtr<FKit>>;
// Independent futures. A missing or malformed car leaves just that bay empty.
FWork Loads[1+ElectricCount];
}

bool Electric(const FString& Id) { return KitIndex(Id)>0; }

bool Available(const FString& Id)
{
    const int32 Index=KitIndex(Id);
    return Index!=INDEX_NONE && !FParse::Param(FCommandLine::Get(),Index ? TEXT("PalmNoEV") : TEXT("NoCalima")) &&
           FPaths::FileExists(KitPath(Index));
}

void Prepare(const FString& Id)
{
    check(IsInGameThread());
    const int32 Index=KitIndex(Id);
    if (Index==INDEX_NONE || Loads[Index].IsValid() || !Available(Id)) return;
    const bool bTail=!Index && CVarTail.GetValueOnGameThread()!=0;
    Loads[Index]=Async(EAsyncExecution::ThreadPool,[File=KitPath(Index),bCalima=Index==0,bTail,bAero=Id==TEXT("SU7")]() -> TSharedPtr<FKit>
    {
        TSharedPtr<FKit> Data=MakeShared<FKit>();
        Data->bWantsTail=bTail;
        return Data->Read(File,bCalima,bAero) ? Data : nullptr;
    });
}

bool Assemble(UObject* Owner, FPackage& Out,const FString& Id)
{
    check(IsInGameThread());
    const double Begin=FPlatformTime::Seconds();
    const int32 Index=KitIndex(Id);
    if (Index==INDEX_NONE) return false;
    const bool bEV=Index!=0;
    Prepare(Id);
    FWork& Pending=Loads[Index];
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
    // The materials are cooked on the traffic's account. An older cook without them keeps the plain looks.
    UMaterialInterface* const Paint=Cooked(TEXT("M_PalmCarPaint"));
    UMaterialInterface* const Coat=CVarCoat.GetValueOnGameThread()!=0 ? Paint : nullptr;
    UMaterialInterface* const Clear=CVarGlass.GetValueOnGameThread()!=0 ? Cooked(TEXT("M_PalmGlazing")) : nullptr;
    const bool bWheels=!bEV && CVarWheels.GetValueOnGameThread()!=0;
    UTexture2D* const Dust=Paint ? PalmPicture::Make(Data->Dust) : nullptr;
    UTexture2D* const Gaps=Coat && !bEV ? PalmPicture::Make(Data->Gaps,false) : nullptr;
    if (Data->bTail)
    {
        const auto Metal=[&](int32 I, const FLinearColor& Colour, float Rough)
        {
            FFinish& F=Data->Finish[I];
            F.Picture=2; F.Colour=Colour; F.Glow=FLinearColor::Black; F.Metal=1.f; F.Rough=Rough;
        };
        Metal(Pipe,{.62f,.59f,.55f,1.f},.17f);
        Metal(Chrome,{.78f,.78f,.80f,1.f},.10f);
        Metal(Blade,{.20f,.205f,.22f,1.f},.30f);
    }
    if (bWheels)
    {
        const auto Set=[&](int32 I, const FLinearColor& Colour, float Metal, float Rough)
        {
            FFinish& F=Data->Finish[I];
            F.Colour=Colour; F.Metal=Metal; F.Rough=Rough;
        };
        Set(17,{.66f,.66f,.68f,1.f},1.f,.27f);         // the disc
        Set(18,{.027f,.026f,.026f,1.f},0.f,.62f);      // the wall of the tyre has a little sheen, its tread none
        Set(19,{.018f,.018f,.019f,1.f},0.f,.88f);
        Set(20,{.80f,.75f,.65f,1.f},1.f,.16f);         // cut edges of the spokes
    }
    UMaterialInterface* Materials[MaxSlots]{};
    for (int32 I=0; I<MaxSlots; ++I)
    {
        const FFinish& F=Data->Finish[I];
        if (F.Picture==255) continue;
        if (I==1 || I==int32(RearPane)) { Materials[I]=Glass; continue; }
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
    int32 Fresh=0;
    FLacquer Finish=Copper;
    if (bEV)
    {
        // EV meshes have actual shut lines. Do not impose the Calima's panel drawing,
        // red leather upholstery, tyre profile, caliper coating or sill transfers.
        Finish.Colour=Finish.Finer.Colour=Data->Finish[Shell].Colour;
        Finish.Colour.A=Finish.Finer.Colour.A=0.f;
        Finish.Metal=Finish.Finer.Metal=Data->Finish[Shell].Metal;
        // The cyan car has a satin clear coat and the white car a finer
        // pearl finish. Keep the courtyard reflection off the headlamp seam.
        const bool bBlue=Id==TEXT("SU7");
        Finish.Clear=Finish.Finer.Clear=bBlue ? .178f : .157f;
        Finish.Low=Finish.Finer.Low=bBlue ? .325f : .308f;
        Finish.High=Finish.Finer.High=bBlue ? .494f : .454f;
        Finish.Flake=Finish.Finer.Flake=bBlue ? .52f : .493f;
        Finish.Finer.Peel=bBlue ? .168f : .158f;
        Finish.Finer.Sun=.023f;
        Finish.Dust=.029f;
        Finish.bGaps=false;
    }
    else PalmCabin::Dress(Owner,Materials);
    for (int32 K=0; K<Data->PieceCount; ++K)
    {
        const FPart& Piece=Data->Pieces[K];
        Out.Hinge[K]=Piece.Pivot;
        // Dents and dust are kept in the frame of a piece, so none shares its lacquer with another.
        UMaterialInterface* Worn[MaxSlots];
        FMemory::Memcpy(Worn,Materials,sizeof(Worn));
        const auto Lay=[&](int32 I, UMaterialInterface* New) { if (New && Piece.Slots.Contains(I)) { Worn[I]=New; ++Fresh; } };
        if ((K<3 || K==BladePart) && Coat)
        {
            // The pickup has rolled stainless with a directional normal in the kit.
            if (Id!=TEXT("Cybertruck")) Lay(Shell,Spray(Coat,Owner,Finish,Piece.Pivot,Dust,Gaps));
            Lay(Gloss,Spray(Coat,Owner,Black,Piece.Pivot,Dust,nullptr));
        }
        if (K<3 && Clear)
        {
            const float Door=K==0 ? 0.f : K==1 ? -1.f : 1.f;
            if (!bEV) Lay(Pane,Glaze(Clear,Owner,Door));
            else
            {
                // Register the EV preset itself with CarSurface. Registering
                // the coupe values first lets a quality toggle erase the tint.
                const auto FitPane=[&](int32 Slot,float Opacity,const FLinearColor& Tint)
                {
                    if (!Piece.Slots.Contains(Slot)) return;
                    auto* const Window=UMaterialInstanceDynamic::Create(Clear,Owner);
                    if (!Window) return;
                    Window->SetScalarParameterValue(TEXT("Door"),Door);
                    Window->SetScalarParameterValue(TEXT("Clear"),Opacity*.89f);
                    Window->SetVectorParameterValue(TEXT("Tint"),Tint);
                    FPalmCarSurface(Window).Number(TEXT("Clear"),Opacity).Colour(TEXT("Tint"),Tint);
                    Lay(Slot,Window);
                };
                // Keep the forward view and optical covers separate from the
                // side treatment. The pickup's roof and sail glass are darker.
                const bool bPickup=Id==TEXT("Cybertruck");
                const bool bBlue=Id==TEXT("SU7");
                const float Density=K==0 ? (bPickup ? .299f : .223f) :
                    (bPickup ? .767f : bBlue ? .659f : .617f);
                FitPane(Pane,Density,K==0 ? FLinearColor(.006f,.014f,.021f,1.f) :
                    FLinearColor(.007f,.020f,bPickup ? .043f : .031f,1.f));
                if (K==0) FitPane(RearPane,bPickup ? .912f : .851f,FLinearColor(.005f,.015f,.025f,1.f));
            }
        }
        if (!bEV && (K==1 || K==2)) Lay(PalmCabin::DoorFinish,PalmCabin::DoorCard());
        if (!bEV && (K==5 || K==6)) for (const uint32 Each : {PalmCabin::TyreWall,PalmCabin::TyreTread}) Lay(int32(Each),PalmCabin::RearRubber(Each));
        if (K>=3 && K<7 && bWheels && Paint) Lay(21,Spray(Paint,Owner,Spoke,FVector::ZeroVector,Dust,nullptr));
        if (K>=8 && bWheels && Paint) Lay(16,Spray(Paint,Owner,Caliper,FVector::ZeroVector,Dust,nullptr));
        if (!(Out.Mesh[K]=Piece.Make(Owner,Worn))) return false;
    }
    if (bEV)
    {
        UE_LOG(LogTemp,Display,TEXT("PALM_EV ready id=%s parts=%d vertices=%d faces=%d,%d,%d slots=%d glass=%d ms=%.1f"),
               *Id,Data->PieceCount,Data->Points,Data->Faces[0],Data->Faces[1],Data->Faces[2],Fresh,Clear ? 1 : 0,(FPlatformTime::Seconds()-Begin)*1000.);
        return true;
    }
    UE_LOG(LogTemp,Display,TEXT("PALM_CALIMA ready parts=%d vertices=%d faces=%d,%d,%d wait_ms=%.1f"),
           Parts,Data->Points,Data->Faces[0],Data->Faces[1],Data->Faces[2],(FPlatformTime::Seconds()-Begin)*1000.);
    UE_LOG(LogTemp,Display,TEXT("PALM_CALIMA_SKIN coat=%d glass=%d wheels=%d tail=%d surfaces=%d"),
           Coat ? 1 : 0,Clear ? 1 : 0,bWheels ? 1 : 0,Data->bTail ? 1 : 0,Fresh);
    return true;
}

void Drive(UStaticMeshComponent* Body,TConstArrayView<TObjectPtr<UStaticMeshComponent>> Wheel,
           TConstArrayView<TObjectPtr<UStaticMeshComponent>> Detail,float Steer,bool bStop,bool bRunning,bool bElectric)
{
    if ((Detail.Num()!=5 && !(bElectric && Detail.Num()==7)) || Wheel.Num()!=4) return;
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
    if (!bElectric) PalmCabin::Roll(Wheel);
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
    Weather(Body);
}

void Indicator(UStaticMeshComponent* Body,const FLinearColor& Signal)
{
    if (!Body) return;
    const int32 Slot=Body->GetMaterialIndex(Label(28));
    if (Slot!=INDEX_NONE)
        if (auto* Strip=Cast<UMaterialInstanceDynamic>(Body->GetMaterial(Slot)))
            Strip->SetVectorParameterValue(TEXT("Glow"),Signal);
}

void Refresh(UStaticMeshComponent* Body) { if (Body) Weather(Body); }
}
