// The original window sill belongs to the static cabin, even between the
// two pillars. Separate its existing triangles so that the seal, glass,
// trim and paint ride on the hinge. This operates on the installed mesh.
// There is no second copy of the vehicle asset to import or distribute.
#include "Containers/Ticker.h"
#include "PhysicsEngine/BodySetup.h"
#include "RenderingThread.h"
#include "RHIGPUReadback.h"
#include "StaticMeshResources.h"
#include "UObject/StrongObjectPtr.h"

namespace PalmSolanoRail
{
enum EStream : int32 { Positions, Bases, TexCoords, Colours, Indices, Streams };

struct FPlane
{
    TUniquePtr<FRHIGPUBufferReadback> Read;
    TArray<uint8> Bytes;
    uint32 Stride = 0;

    bool Copy(FRHICommandListImmediate& Cmd, FRHIBuffer* Src, uint32 Count, uint32 Element)
    {
        if (!Src || !Count || !Element || uint64(Count)*Element > Src->GetSize() || uint64(Count)*Element > 32*1024*1024) return false;
        Stride = Element;
        Bytes.SetNumUninitialized(Count*Stride);
        Read = MakeUnique<FRHIGPUBufferReadback>(FName(TEXT("CoupeSeal")));
        Read->EnqueueCopy(Cmd,Src,Bytes.Num());
        return true;
    }
    bool Take()
    {
        if (!Read) return true;
        const void* Data = Read->Lock(Bytes.Num());
        if (!Data) return false;
        FMemory::Memcpy(Bytes.GetData(),Data,Bytes.Num());
        Read->Unlock();
        Read.Reset();
        return true;
    }
    void CopyTo(void* Out, TConstArrayView<uint32> Vertices) const
    {
        uint8* Dest = static_cast<uint8*>(Out);
        for (uint32 V : Vertices)
        {
            FMemory::Memcpy(Dest,Bytes.GetData()+V*Stride,Stride);
            Dest += Stride;
        }
    }
};

struct FRead
{
    FPlane Plane[Streams];
    uint32 Count = 0, Channels = 0, NumIndices = 0;
    bool bFull = false, bPrecise = false;
    std::atomic<int32> State{0};

    bool Start(FRHICommandListImmediate& Cmd, const FStaticMeshLODResources& Lod)
    {
        const auto& P = Lod.VertexBuffers.PositionVertexBuffer;
        const auto& T = Lod.VertexBuffers.StaticMeshVertexBuffer;
        const auto& C = Lod.VertexBuffers.ColorVertexBuffer;
        const auto& I = Lod.IndexBuffer;
        Count = P.GetNumVertices();
        Channels = T.GetNumTexCoords();
        bFull = T.GetUseFullPrecisionUVs();
        bPrecise = T.GetUseHighPrecisionTangentBasis();
        NumIndices = I.GetNumIndices();
        if (Count < 1000 || Count > 400000 || T.GetNumVertices()!=Count || !Channels || Channels > 8 ||
            NumIndices < 60000 || NumIndices > 800000 || NumIndices%3 || P.GetStride()!=sizeof(FVector3f)) return false;

        return Plane[Positions].Copy(Cmd,P.VertexBufferRHI.GetReference(),Count,sizeof(FVector3f)) &&
            Plane[Bases].Copy(Cmd,T.TangentsVertexBuffer.VertexBufferRHI.GetReference(),Count,bPrecise ? 16 : 8) &&
            Plane[TexCoords].Copy(Cmd,T.TexCoordVertexBuffer.VertexBufferRHI.GetReference(),Count,Channels*(bFull ? 8 : 4)) &&
            (!C.GetNumVertices() || (C.GetNumVertices()==Count && C.GetStride()==sizeof(FColor) &&
                Plane[Colours].Copy(Cmd,C.VertexBufferRHI.GetReference(),Count,sizeof(FColor)))) &&
            Plane[Indices].Copy(Cmd,I.IndexBufferRHI.GetReference(),NumIndices,I.Is32Bit() ? 4 : 2);
    }
    void Poll()
    {
        for (const FPlane& P : Plane)
            if (P.Read && !P.Read->IsReady()) { State.store(1); return; }
        for (FPlane& P : Plane)
            if (!P.Take()) { State.store(-1); return; }
        State.store(2);
    }
    uint32 Vertex(uint32 I) const
    {
        const FPlane& P = Plane[Indices];
        return P.Stride == 4 ? reinterpret_cast<const uint32*>(P.Bytes.GetData())[I] : reinterpret_cast<const uint16*>(P.Bytes.GetData())[I];
    }
    FVector3f Car(uint32 I) const
    {
        const FVector3f V = reinterpret_cast<const FVector3f*>(Plane[Positions].Bytes.GetData())[I];
        return FVector3f(-V.X,-V.Y,V.Z);
    }
};

// A remap per part keeps UV seams and hard edges intact. Do not weld corners.
struct FPart
{
    TArray<uint32> Draw, Vertices;
    TArray<FStaticMeshSection> Sections;
    TArray<int32> Remap;

    void Add(int32 Slot, uint32 A, uint32 B, uint32 C)
    {
        if (Sections.IsEmpty() || Sections.Last().MaterialIndex != Slot)
        {
            FStaticMeshSection& Section = Sections.AddDefaulted_GetRef();
            Section.FirstIndex = Draw.Num();
            Section.MaterialIndex = Slot;
            Section.MinVertexIndex = MAX_uint32;
            Section.MaxVertexIndex = 0;
            Section.bEnableCollision = false;
            Section.bCastShadow = true;
        }
        auto& Section = Sections.Last();
        for (const uint32 V : {A,B,C})
        {
            if (Remap[V]==INDEX_NONE) Remap[V] = Vertices.Add(V);
            const uint32 NewIndex = Remap[V];
            Draw.Add(NewIndex);
            Section.MinVertexIndex = FMath::Min(Section.MinVertexIndex,NewIndex);
            Section.MaxVertexIndex = FMath::Max(Section.MaxVertexIndex,NewIndex);
        }
        ++Section.NumTriangles;
    }

    UStaticMesh* Make(const FRead& Read, UStaticMesh& Old) const
    {
        UStaticMesh* Mesh = NewObject<UStaticMesh>(GetTransientPackage(),NAME_None,RF_Transient);
        Mesh->NeverStream = Mesh->bDoFastBuild = true;
        Mesh->GetStaticMaterials() = Old.GetStaticMaterials();
        Mesh->SetRenderData(MakeUnique<FStaticMeshRenderData>());
        auto& Data = *Mesh->GetRenderData();
        Data.AllocateLODResources(1);
        auto& Lod = Data.LODResources[0];
        auto& Pos = Lod.VertexBuffers.PositionVertexBuffer;
        auto& T = Lod.VertexBuffers.StaticMeshVertexBuffer;
        auto& C = Lod.VertexBuffers.ColorVertexBuffer;
        const uint32 N = Vertices.Num();
        Pos.Init(N,false);
        T.SetUseFullPrecisionUVs(Read.bFull);
        T.SetUseHighPrecisionTangentBasis(Read.bPrecise);
        T.Init(N,Read.Channels,false);
        if (uint32(T.GetTangentSize())!=N*Read.Plane[Bases].Stride || uint32(T.GetTexCoordSize())!=N*Read.Plane[TexCoords].Stride) return nullptr;
        Read.Plane[Positions].CopyTo(Pos.GetVertexData(),Vertices);
        Read.Plane[Bases].CopyTo(T.GetTangentData(),Vertices);
        Read.Plane[TexCoords].CopyTo(T.GetTexCoordData(),Vertices);
        if (Read.Plane[Colours].Stride)
        {
            C.Init(N,false);
            Read.Plane[Colours].CopyTo(C.GetVertexData(),Vertices);
        }
        for (const auto& Section : Sections)
        {
#if WITH_EDITOR
            Mesh->GetSectionInfoMap().Set(0,Lod.Sections.Num(),FMeshSectionInfo(Section.MaterialIndex));
#endif
            Lod.Sections.Add(Section);
        }
        Lod.IndexBuffer.SetIndices(Draw,EIndexBufferStride::AutoDetect);
        FBox Box(ForceInit);
        for (uint32 I=0; I<N; ++I) Box += FVector(Pos.VertexPosition(I));
        Data.Bounds = FBoxSphereBounds(Box);
        Data.ScreenSize[0].Default = 1.f;
        if (Mesh->bSupportRayTracing) Data.InitializeRayTracingRepresentationFromRenderingLODs();
        Mesh->InitResources();
        Mesh->CalculateExtendedBounds();
        Mesh->CreateBodySetup();
        Mesh->GetBodySetup()->bNeverNeedsCookedCollisionData = true;
        Mesh->GetBodySetup()->bCreatedPhysicsMeshes = true;
        return Mesh;
    }
};

struct FFit
{
    TWeakObjectPtr<UStaticMeshComponent> Body;
    TWeakObjectPtr<UPalmCarPart> Sills[2];
    bool bMoving[2]{};
};

struct FKit
{
    TWeakObjectPtr<UWorld> World;
    TStrongObjectPtr<UStaticMesh> Source, Piece[3];
    TSharedPtr<FRead,ESPMode::ThreadSafe> Grab;
    TArray<FFit> Cars;
    bool bValid = false;

    bool Cut(const FRead& Data)
    {
        const double Begin = FPlatformTime::Seconds();
        FPart Parts[3];
        for (FPart& Part : Parts) Part.Remap.Init(INDEX_NONE,Data.Count);
        for (const auto& Section : Source->GetRenderData()->LODResources[0].Sections)
        {
            if (uint64(Section.FirstIndex)+3ull*Section.NumTriangles > Data.NumIndices ||
                !Source->GetStaticMaterials().IsValidIndex(Section.MaterialIndex)) return false;
            for (uint32 T=0; T<Section.NumTriangles; ++T)
            {
                const uint32 I = Section.FirstIndex+T*3;
                const uint32 A = Data.Vertex(I), B = Data.Vertex(I+1), C = Data.Vertex(I+2);
                if (A>=Data.Count || B>=Data.Count || C>=Data.Count) return false;
                const FVector3f P = Data.Car(A), Q = Data.Car(B), R = Data.Car(C);
                const FVector3f M = (P+Q+R)/3.f;
                // Stay inside both pillars. The forward cut slopes with
                // the windscreen; the end faces remain on the body.
                const bool bSeal = M.X > -36.65f && M.X < 49.f-.62f*FMath::Max(0.f,M.Z-83.f) &&
                    FMath::Abs(M.Y) > 65.f && FMath::Abs(M.Y) < 93.f && M.Z > 73.f && M.Z < 89.f &&
                    FMath::Max3(P.Y,Q.Y,R.Y)-FMath::Min3(P.Y,Q.Y,R.Y) < 25.f;
                Parts[bSeal ? (M.Y<0.f ? 1 : 2) : 0].Add(Section.MaterialIndex,A,B,C);
            }
        }
        const int32 Body = Parts[0].Draw.Num()/3, L = Parts[1].Draw.Num()/3, R = Parts[2].Draw.Num()/3;
        // A different body or LOD must retain its original panels.
        if (Body<63500 || Body>66000 || L<515 || L>558 || R<515 || R>558 ||
            uint32(Body+L+R)*3!=Data.NumIndices) return false;
        for (int32 I=0; I<3; ++I)
        {
            Piece[I].Reset(Parts[I].Make(Data,*Source.Get()));
            if (!Piece[I].IsValid()) return false;
        }
        UE_LOG(LogTemp,Display,TEXT("PALM_SILL ready tris=%u cabin=%d left=%d right=%d build_ms=%.2f"),
            Data.NumIndices/3,Body,L,R,1000.*(FPlatformTime::Seconds()-Begin));
        return true;
    }

    bool Tick()
    {
        if (!World.IsValid() || !Source.IsValid()) return false;
        if (!Grab)
        {
            if (!bValid) return false;
            Cars.RemoveAllSwap([](const FFit& Car){return !Car.Body.IsValid();});
            return true;
        }
        const int32 State = Grab->State.load();
        if (State==1)
        {
            Grab->State.store(0);
            ENQUEUE_RENDER_COMMAND(PalmSillPoll)([Data=Grab](FRHICommandListImmediate&){ Data->Poll(); });
        }
        else if (State!=0)
        {
            bValid = State==2 && Cut(*Grab);
            if (!bValid)
                UE_LOG(LogTemp,Display,TEXT("PALM_SILL unchanged state=%d vertices=%u indices=%u"),State,Grab->Count,Grab->NumIndices);
            Grab.Reset();
        }
        return true;
    }
};

static TWeakPtr<FKit> Current;

// Once per world, asynchronously. None of the readback or mesh building
// belongs in a door tick, and this must never flush the rendering thread.
static void Prepare(UWorld* World, UStaticMesh* Cabin)
{
    if (!World || !World->IsGameWorld() || !FApp::CanEverRender() || !Cabin || !Cabin->GetRenderData() ||
        Cabin->GetRenderData()->LODResources.Num()!=1) return;
    const auto Prior = Current.Pin();
    if (Prior && Prior->Source.Get()==Cabin && Prior->World.Get()==World) return;
    const auto Kit = MakeShared<FKit>();
    Kit->World = World;
    Kit->Source.Reset(Cabin);
    Kit->Grab = MakeShared<FRead,ESPMode::ThreadSafe>();
    Current = Kit;
    const auto* Lod = &Cabin->GetRenderData()->LODResources[0];
    ENQUEUE_RENDER_COMMAND(PalmSillGrab)([Data=Kit->Grab,Lod](FRHICommandListImmediate& Cmd)
    {
        Data->State.store(Data->Start(Cmd,*Lod) ? 1 : -1);
    });
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Kit](float){return Kit->Tick();}));
}

static void Swing(APalmVehicle& Car, UStaticMeshComponent& Cabin, UStaticMeshComponent& Left,
    UStaticMeshComponent& Right, const FVector& LeftPin, const FVector& RightPin, float Side, float Degrees)
{
    const auto Kit = Current.Pin();
    if (!Kit || !Kit->bValid || Kit->World.Get()!=Car.GetWorld()) return;
    auto* Existing = Kit->Cars.FindByPredicate([&](const FFit& One){return One.Body.Get()==&Cabin;});
    if (!Existing && Degrees<=0.f) return;
    if (!Existing)
    {
        if (Cabin.GetStaticMesh()!=Kit->Source.Get()) return;
        FFit& Made = Kit->Cars.AddDefaulted_GetRef();
        Made.Body = &Cabin;
        for (int32 K=0; K<2; ++K)
        {
            const FVector Pin = K ? RightPin : LeftPin;
            auto* Strip = NewObject<UPalmCarPart>(&Car,NAME_None,RF_Transient);
            Car.AddInstanceComponent(Strip);
            Strip->SetupAttachment(K ? &Right : &Left);
            Strip->SetMobility(EComponentMobility::Movable);
            Strip->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Strip->SetGenerateOverlapEvents(false);
            Strip->SetVisibility(false);
            Strip->SetStaticMesh(Kit->Piece[K+1].Get());
            // Closed meshes face backwards. Undo the pivot translation
            // in leaf space, then inherit the moving door transform.
            Strip->SetRelativeLocation(FVector(Pin.X,Pin.Y,-Pin.Z));
            Strip->RegisterComponent();
            Made.Sills[K] = Strip;
        }
        Existing = &Made;
        UE_LOG(LogTemp,Display,TEXT("PALM_SILL installed car=%s"),*Car.GetName());
    }
    auto& Fit = *Existing;
    Fit.bMoving[Side<0.f ? 0 : 1] = Degrees>0.f;
    UStaticMesh* const Seen = Cabin.GetStaticMesh();
    // A wreck or another system may own this mesh now. Never undo its work.
    const bool bUsing = Seen==Kit->Piece[0].Get();
    const bool bNeed = (Fit.bMoving[0] || Fit.bMoving[1]) && (bUsing || Seen==Kit->Source.Get()) &&
        Fit.Sills[0].IsValid() && Fit.Sills[1].IsValid();
    if (bUsing!=bNeed) Cabin.SetStaticMesh(bNeed ? Kit->Piece[0].Get() : Kit->Source.Get());
    for (const auto& Part : Fit.Sills)
    {
        if (auto* Sill = Part.Get())
        {
            if (bNeed)
                for (int32 J=0; J<Cabin.GetNumMaterials(); ++J)
                    if (Cabin.GetMaterial(J)!=Sill->GetMaterial(J)) Sill->SetMaterial(J,Cabin.GetMaterial(J));
            if (Sill->IsVisible()!=bNeed) Sill->SetVisibility(bNeed);
        }
    }
}
}
