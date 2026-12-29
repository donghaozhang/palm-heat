#include "PalmDent.h"
#include "PalmCarPane.h"
#include "PalmCarWreck.h"
#include "PalmCrashFx.h"
#include "PalmDoorAjar.h"
#include "PalmSound.h"
#include "PalmVehicle.h"

#include "Async/ParallelFor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "StaticMeshResources.h"
#include "Tasks/Task.h"
#include "UObject/StrongObjectPtr.h"

#include <atomic>

using PalmDentShape::FBend; using PalmDentShape::FSkin; using PalmDentShape::Noise;
using FDentFrame = PalmDentShape::FFrame; using FDentTri = PalmDentShape::FTri; using FDentVert = PalmDentShape::FVert;
using enum PalmDentShape::EPart; using enum PalmDentShape::ESlot;

namespace
{
int32 GDents = 1;
FAutoConsoleVariableRef CVarDents(TEXT("palm.Dents"), GDents,
    TEXT("1 = a blow bends the sheet metal of a car where it hit and nowhere else, every dent stays, the lamp there breaks and a bumper comes off at that end; 0 = one round dish for each side of the car, as before."), ECVF_Default);

constexpr int32 MostDents = 14, MostHoles = 24, MostShaped = 7;
constexpr double ShapeAt = 6500., ShapeUntil = 8500.;       // cm from the camera, as it looks through a lens of ninety degrees
constexpr float LampBreaks = 4.5f;                          // cm that its place was pushed

uint8 SlotOf(const FString& Name)
{
    const auto Has = [&Name](const TCHAR* Word) { return Name.Contains(Word); };
    if (Has(TEXT("Paint"))) return Paint;
    if (Has(TEXT("Headlight")) || Has(TEXT("RedGlass"))) return LampGlass;
    if (Has(TEXT("Glass"))) return Glass;
    if (Has(TEXT("Lights"))) return Lamp;
    if (Has(TEXT("Plastic")) || Has(TEXT("Chrome")) || Has(TEXT("Rubber"))) return Black;
    return Has(TEXT("Bottom")) ? Under : Other;
}

/** 0 the windscreen, 1 the rear window, 2 and 3 those of the doors, 4 and 5 those behind them; left before right. Below the waist or right ahead it is the cover of a lamp: -1. */
int32 PaneOf(const FVector3f& M, const FVector3f& N, int32 Piece, float Roof)
{
    if (Piece > 0) return Piece + 1;
    if (M.Z < .5f * Roof || M.X > 160.f) return -1;
    if (FMath::Abs(N.Y) > .6f) return M.Y < 0.f ? 4 : 5;
    return M.X > 0.f ? 0 : 1;
}

// The car seen from above, without its glass: how high it stands in each cell of a grid.
constexpr int32 TopLong = 76, TopWide = 28;
constexpr float TopCell = 8.f;
int32 CellOf(float X, float Y)
{
    const int32 I = FMath::FloorToInt32(X / TopCell) + TopLong / 2, J = FMath::FloorToInt32(Y / TopCell) + TopWide / 2;
    return I < 0 || I >= TopLong || J < 0 || J >= TopWide ? INDEX_NONE : I * TopWide + J;
}
void Survey(const FSkin& Skin, TFunctionRef<FVector3f(int32)> At, TArray<float>& Tops)
{
    Tops.Init(-1.f, TopLong * TopWide);
    for (const FDentTri& T : Skin.Tris)
    {
        if ((Skin.Slots.IsValidIndex(T.Slot) && Skin.Slots[T.Slot] == Glass) || Skin.Verts[T.V[0]].N.Z + Skin.Verts[T.V[1]].N.Z + Skin.Verts[T.V[2]].N.Z < .9f) continue;
        const FVector3f A = At(T.V[0]), B = At(T.V[1]) - A, C = At(T.V[2]) - A;
        const int32 Steps = FMath::Clamp(FMath::CeilToInt32(FMath::Sqrt(FMath::Max3(B.SizeSquared(), C.SizeSquared(), (B - C).SizeSquared())) / 5.f), 1, 60);
        for (int32 I = 0; I <= Steps; ++I)
            for (int32 J = 0; J <= Steps - I; ++J)
            {
                const FVector3f P = A + B * (float(I) / Steps) + C * (float(J) / Steps);
                if (const int32 Cell = CellOf(P.X, P.Y); Cell != INDEX_NONE) Tops[Cell] = FMath::Max(Tops[Cell], P.Z);
            }
    }
}

/** Null: nobody can read its corners. A packaged game keeps those numbers in memory only for the meshes that say so. */
const FStaticMeshLODResources* Readable(const UStaticMesh* Mesh)
{
    const FStaticMeshRenderData* const Data = Mesh ? Mesh->GetRenderData() : nullptr;
    const FStaticMeshLODResources* const Lod = Data && Data->LODResources.Num() ? &Data->LODResources[0] : nullptr;
    if (!Lod || (FPlatformProperties::RequiresCookedData() && (!Lod->VertexBuffers.PositionVertexBuffer.GetAllowCPUAccess() || !Lod->IndexBuffer.GetAllowCPUAccess()))) return nullptr;
    return Lod->VertexBuffers.PositionVertexBuffer.GetVertexData() ? Lod : nullptr;
}

/** Turned round: the meshes of the cars look backwards. */
FVector3f Turned(const FVector3f& V) { return FVector3f(-V.X, -V.Y, V.Z); }
}

/** One mesh as it was built. All cars that have it read the same. */
struct UPalmDents::FSource
{
    TStrongObjectPtr<UStaticMesh> Mesh;
    TStrongObjectPtr<UStaticMesh> Copy;                 // of the same shape and there to be read only; it is let go of once that is done
    TSharedPtr<FStreamableHandle> Coming;
    FSkin Skin;
    FDentFrame Frame;
    FVector3f Offset = FVector3f::ZeroVector;
    TArray<TPair<FVector3f, FVector3f>> Rims[6];        // the edge of each pane
    TArray<FVector3f> Panes[6];                         // its triangles, corner by corner
    TArray<FVector4f> Balls;                            // round each triangle, for the way of a bullet
    TArray<float> Tops;
    FVector3f Middles[6];
    int32 Piece = 0, BlackSlot = INDEX_NONE;
    bool bFineUv = false, bFineTangents = false, bNone = false, bInk = false;
    std::atomic<bool> bReady { false };
    UE::Tasks::FTask Work;
};

struct UPalmDents::FBuilt
{
    TUniquePtr<FStaticMeshRenderData> Data[3];
    TArray<float> Tops[3];
    int32 Tris = 0;
    uint8 Dark = 0;
    double Ms = 0.;
};

struct UPalmDents::FOne
{
    TWeakObjectPtr<APalmVehicle> Car;
    TArray<FPalmDent> Dents;
    float Drop[2] = {}, Loose[2] = { -1.f, -1.f };
    struct FStar { FVector3f At = FVector3f::ZeroVector, Out = FVector3f::ZeroVector; float Reach = 40.f, Level = .5f; uint8 Pane = 0; bool bShot = false; };
    TArray<FStar> Stars;
    uint8 Stage[6] = {}, Shots[6] = {};                 // 0 whole, 1 cracked, 2 fallen out
    double CrackedAt[6] = {};
    uint64 Rang = 0;                                    // the frame in which its glass was heard last
    float Sunk[4] = { -1.f, -1.f, -1.f, -1.f };         // by the last blow on each side
    uint8 Gone = 0, Dark = 0;
    uint32 Stamp = 0, Making = 0, Worn = 0;
    uint64 Struck = 0;                                  // the frame of the last blow
    double Due = 0., MadeAt = -10.;
    float Far = 0.f;
    TSharedPtr<FSource> From[3];
    TSharedPtr<FBuilt> Built;
    TArray<float> Tops[3];                              // of the mesh that it wears
    UE::Tasks::FTask Work;
    TWeakObjectPtr<UStaticMeshComponent> Pieces[3];
    TStrongObjectPtr<UStaticMesh> Next[3];
    TWeakObjectPtr<UStaticMeshComponent> Trial[3];      // tries the new skin on, out of sight, until the engine can draw it
    TArray<TPair<TWeakObjectPtr<UStaticMeshComponent>, FTransform>> Moved;      // small things that went with the metal, and where they were
    FBend Bend;
    bool bShaped = false, bWaits = false;
};

struct UPalmDents::FOld
{
    TStrongObjectPtr<UStaticMesh> Mesh;
    uint64 Since = 0;
    bool bReleased = false;
};

const FName UPalmDents::Stiff(TEXT("PalmStiff"));
void UPalmDents::Settle(const APalmVehicle& Car)
{
    UPalmDents* const S = In(&Car);
    FOne* const One = S ? S->Of(Car) : nullptr;
    if (One && One->bShaped) S->Rest(*One, UPalmCarWreck::MetalOf(Car));
}
UPalmDents* UPalmDents::In(const UObject* C) { const UWorld* World = C ? C->GetWorld() : nullptr; return World && GDents ? World->GetSubsystem<UPalmDents>() : nullptr; }
UPalmDents::FOne* UPalmDents::Of(const APalmVehicle& Car) const
{
    for (const TSharedPtr<FOne>& Each : Cars) if (Each->Car.Get() == &Car) return Each.Get();
    return nullptr;
}
bool UPalmDents::Shaped(const APalmVehicle& Car)
{
    const UPalmDents* const S = In(&Car);
    const FOne* const One = S ? S->Of(Car) : nullptr;
    return One && One->bShaped;
}
uint32 UPalmDents::ShapeOf(const APalmVehicle& Car)
{
    const UPalmDents* const S = In(&Car);
    const FOne* const One = S ? S->Of(Car) : nullptr;
    if (!One || !One->bShaped) return 0;
    // Bullet holes do not count: under fire there are four of them a second, and nothing that lies on the metal moves.
    uint32 Is = One->Bend.Drop[0] + One->Bend.Drop[1] > 0.f ? HashCombineFast(GetTypeHash(One->Bend.Drop[0]), GetTypeHash(One->Bend.Drop[1])) | 1u : 0u;
    for (const FPalmDent& D : One->Bend.Dents) if (D.Kind != FPalmDent::Hole) Is = HashCombineFast(Is, HashCombineFast(GetTypeHash(D.Deep), GetTypeHash(D.Half))) | 1u;
    return Is;
}
TSharedPtr<const FBend> UPalmDents::BendOf(const APalmVehicle& Car)
{
    const UPalmDents* const S = In(&Car);
    const FOne* const One = S ? S->Of(Car) : nullptr;
    if (!One || !One->bShaped) return nullptr;
    const TSharedRef<FBend> Copy = MakeShared<FBend>(One->Bend);
    Copy->Dents.RemoveAll([](const FPalmDent& D) { return D.Kind == FPalmDent::Hole; });
    return Copy;
}
uint8 UPalmDents::PartAt(const FDentFrame& F, const FVector3f& At) { return At.X > .78f * F.Nose && At.Z < F.Belt ? Nose : At.X < .78f * F.Tail && At.Z < .6f * F.Roof ? Stern : Shell; }
uint8 UPalmDents::Dark(const APalmVehicle& Car)
{
    const UPalmDents* const S = In(&Car);
    const FOne* const One = S ? S->Of(Car) : nullptr;
    return One && One->bShaped ? One->Dark : 0;
}
FVector UPalmDents::Now(const APalmVehicle& Car, const FVector& Place)
{
    const UPalmDents* const S = In(&Car);
    const FOne* const One = S ? S->Of(Car) : nullptr;
    return One && One->bShaped ? FVector(One->Bend.Of(FVector3f(Place), Shell)) : Place;
}
float UPalmDents::Sunk(const APalmVehicle& Car, uint8 Side)
{
    const UPalmDents* const S = In(&Car);
    const FOne* const One = S ? S->Of(Car) : nullptr;
    return One && Side < 4 ? One->Sunk[Side] : -1.f;
}
bool UPalmDents::Top(const APalmVehicle& Car, float X, float Y, float& Height)
{
    const UPalmDents* const S = In(&Car);
    const FOne* const One = S ? S->Of(Car) : nullptr;
    const int32 Cell = CellOf(X, Y);
    Height = -1.f;
    for (int32 I = 0; One && Cell != INDEX_NONE && I < 3; ++I)
    {
        const TArray<float>* const Tops = One->bShaped ? &One->Tops[I] : One->From[I] && One->From[I]->bReady ? &One->From[I]->Tops : nullptr;
        if (Tops && Tops->IsValidIndex(Cell)) Height = FMath::Max(Height, (*Tops)[Cell]);
    }
    return Height > 0.f;
}
bool UPalmDents::Dishes(const APalmVehicle& Car, int32 Piece, FPalmDish (&Out)[4])
{
    const UPalmDents* const S = In(&Car);
    const FOne* const One = S ? S->Of(Car) : nullptr;
    if (!One) return false;
    if (One->Dents.Num() == 0) return true;          // a window has a hole, and the metal none
    TArray<TPair<float, const FPalmDent*>, TInlineAllocator<40>> Order;
    const FPalmCarMetal Metal = UPalmCarWreck::MetalOf(Car);
    const FBox Box = Piece < 3 && Metal.Pieces[Piece] && Metal.Pieces[Piece]->GetStaticMesh() ? Metal.Pieces[Piece]->GetStaticMesh()->GetBoundingBox().TransformBy(FTransform(FRotator(0., 180., 0.), Metal.Pieces[Piece]->GetRelativeLocation())) : FBox(ForceInit);
    for (const FPalmDent& D : One->Dents)
    {
        const float Off = Box.IsValid ? float(FMath::Sqrt(Box.ComputeSquaredDistanceToPoint(FVector(D.At)))) : 0.f, Reach = D.Kind == FPalmDent::Hole ? 4.f : D.Half + D.Deep + 12.f;
        if (Off < Reach) Order.Add({ (D.Kind == FPalmDent::Crush ? D.Deep : D.Kind == FPalmDent::Scrape ? 5.f : 1.f) * (1.f - .8f * Off / Reach), &D });
    }
    Order.Sort([](const auto& A, const auto& B) { return A.Key > B.Key; });
    const int32 Many = FMath::Min(4, Order.Num());
    for (int32 I = 0; I < Many; ++I)
    {
        const FPalmDent& D = *Order[I].Value;
        FPalmDish& Dish = Out[I];
        Dish.Centre = FVector(D.At);
        if (D.Kind != FPalmDent::Hole) Dish.Centre.Z = FMath::Clamp(.5 * (FMath::Max(D.Low, 20.f) + FMath::Min(D.High, .75f * float(Metal.Size.Z))), .24 * Metal.Size.Z, .5 * Metal.Size.Z);
        Dish.Push = FVector(D.In) * double(D.Deep);
        Dish.Radius = D.Kind == FPalmDent::Hole ? 9.f : D.Kind == FPalmDent::Scrape ? FMath::Min(D.Half + 20.f, 120.f) : FMath::Clamp(D.Half + 1.25f * D.Deep + 12.f, 34.f, 190.f);
        Dish.Level = D.Kind == FPalmDent::Hole ? .5f : D.Kind == FPalmDent::Scrape ? .75f * D.Rub : FMath::Clamp(.55f * FMath::Pow(FMath::Clamp(D.Force, 0.f, 1.f), .3f), 0.f, 1.f);
    }
    // Two dishes half a ripple apart have none of the ripples that the material puts into one.
    for (int32 I = Many, K = 0; I < 4 && K < Many; ++I, ++K)
    {
        const FPalmDent& D = *Order[K].Value;
        if (D.Kind != FPalmDent::Crush) { Out[I] = FPalmDish(); continue; }
        const double Half = .25 * 2. * UE_PI / .115;
        const FVector Aside = D.Side < 2 ? FVector(0., Half, 0.) : FVector(Half, 0., 0.);
        Out[K].Push *= .62;
        Out[I] = Out[K];
        Out[K].Centre -= Aside; Out[I].Centre += Aside;
    }
    return true;
}
void UPalmDents::Trim(const APalmVehicle& Car, int32 Piece, UMaterialInstanceDynamic* Skin)
{
    FPalmDish Own[4];
    if (!Skin || !Dishes(Car, Piece, Own)) return;
    static const FName Centres[] = { TEXT("CrashC0"), TEXT("CrashC1"), TEXT("CrashC2"), TEXT("CrashC3") }, Pushes[] = { TEXT("CrashD0"), TEXT("CrashD1"), TEXT("CrashD2"), TEXT("CrashD3") };
    const UStaticMeshComponent* const Part = UPalmCarWreck::MetalOf(Car).Pieces[FMath::Clamp(Piece, 0, 2)];
    const FTransform Bind(FRotator(0., 180., 0.), Part ? Part->GetRelativeLocation() : FVector::ZeroVector);
    for (int32 I = 0; I < 4; ++I)
    {
        const FVector C = Bind.InverseTransformPosition(Own[I].Centre), D = Bind.InverseTransformVectorNoScale(Own[I].Push);
        Skin->SetVectorParameterValue(Centres[I], FLinearColor(C.X, C.Y, C.Z, Own[I].Radius));
        Skin->SetVectorParameterValue(Pushes[I], FLinearColor(D.X, D.Y, D.Z, Own[I].Level));
    }
}
void UPalmDents::Mend(APalmVehicle& Car)
{
    UPalmCarPane::Mend(Car);
    UPalmDents* const S = Car.GetWorld() ? Car.GetWorld()->GetSubsystem<UPalmDents>() : nullptr;
    if (!S) return;
    const int32 I = S->Cars.IndexOfByPredicate([&Car](const TSharedPtr<FOne>& Each) { return Each->Car.Get() == &Car; });
    if (I == INDEX_NONE) return;
    S->Undress(*S->Cars[I], true);
    S->Cars.RemoveAt(I);
}

UStaticMesh* UPalmDents::AsBuilt(const APalmVehicle& Car, int32 Piece)
{
    const int32 I = FMath::Clamp(Piece, 0, 2);
    const UStaticMeshComponent* const Part = UPalmCarWreck::MetalOf(Car).Pieces[I];
    UStaticMesh* const Worn = Part ? Part->GetStaticMesh() : nullptr;
    const UPalmDents* const S = Car.GetWorld() ? Car.GetWorld()->GetSubsystem<UPalmDents>() : nullptr;         // with palm.Dents 0 as well: they are taken off in the next frame only
    const FOne* const One = S && Worn && Worn->GetOuter() == S ? S->Of(Car) : nullptr;
    return One && One->From[I] && One->From[I]->Mesh ? One->From[I]->Mesh.Get() : Worn;
}

// Reading a mesh takes some ten milliseconds, so it is done beside the game as soon as a car with that body comes near.
TSharedPtr<UPalmDents::FSource> UPalmDents::SourceOf(const FPalmCarMetal& Metal, int32 Piece)
{
    UStaticMeshComponent* const Part = Metal.Pieces[Piece];
    UStaticMesh* const Mesh = Part ? Part->GetStaticMesh() : nullptr;
    if (!Mesh) return nullptr;
    for (const TSharedPtr<FSource>& Each : Sources) if (Each->Mesh.Get() == Mesh) return Each;
    if (Mesh->HasAnyFlags(RF_Transient)) return nullptr;            // somebody's own
    TSharedPtr<FSource> S = MakeShared<FSource>();
    Sources.Add(S);
    S->Mesh.Reset(Mesh);
    S->Piece = Piece;
    S->Offset = FVector3f(Part->GetRelativeLocation());
    for (const FStaticMaterial& M : Mesh->GetStaticMaterials())
    {
        const uint8 Kind = SlotOf(M.MaterialInterface ? M.MaterialInterface->GetName() : M.MaterialSlotName.ToString());
        if (Kind == Black && S->BlackSlot == INDEX_NONE) S->BlackSlot = S->Skin.Slots.Num();
        S->Skin.Slots.Add(Kind);
    }
    if (const FStaticMeshLODResources* const Lod = Readable(Mesh)) { Read(S, *Lod); return S; }
    // One that cannot be read may have a copy that can. It comes from the disk while the game goes on: a car that is hit before it is there gets its dents some frames later.
    const FString Name = Mesh->GetName(), Package = TEXT("/Game/PalmDetail/Read/") + Name;
    if (!FPackageName::DoesPackageExist(Package))
    {
        S->bNone = true;
        S->bReady = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_CRASH source mesh=%s cannot be read and has no copy: its dents are those of the material"), *Name);
        return S;
    }
    const FSoftObjectPath Path(Package + TEXT(".") + Name);
    S->Coming = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path, FStreamableDelegate::CreateWeakLambda(this, [S, Path]
    {
        UStaticMesh* const Copy = Cast<UStaticMesh>(Path.ResolveObject());
        const FStaticMeshLODResources* const Lod = Readable(Copy);
        const bool bFits = Lod && Copy->GetStaticMaterials().Num() == S->Skin.Slots.Num();
        UE_LOG(LogTemp, Display, TEXT("PALM_CRASH source mesh=%s copy=%d readable=%d fits=%d"), *Path.GetAssetName(), Copy ? 1 : 0, Lod ? 1 : 0, bFits ? 1 : 0);
        if (bFits) { S->Copy.Reset(Copy); Read(S, *Lod); }
        else { S->bNone = true; S->bReady = true; }
    }));
    if (!S->Coming) { S->bNone = true; S->bReady = true; }          // refused: nobody will be told
    return S;
}

void UPalmDents::Read(const TSharedPtr<FSource>& S, const FStaticMeshLODResources& Lod)
{
    S->Work = UE::Tasks::Launch(UE_SOURCE_LOCATION, [S, &Lod]
    {
        const auto& Pos = Lod.VertexBuffers.PositionVertexBuffer;
        const auto& Tan = Lod.VertexBuffers.StaticMeshVertexBuffer;
        const auto& Col = Lod.VertexBuffers.ColorVertexBuffer;
        const FIndexArrayView Index = Lod.IndexBuffer.GetArrayView();
        const int32 Count = int32(Pos.GetNumVertices());
        FSkin& Skin = S->Skin;
        Skin.Uvs = FMath::Clamp(int32(Tan.GetNumTexCoords()), 1, 4);
        S->bFineUv = Tan.GetUseFullPrecisionUVs(); S->bFineTangents = Tan.GetUseHighPrecisionTangentBasis();
        S->bInk = Col.GetNumVertices() == uint32(Count);
        Skin.Verts.SetNum(Count);
        for (int32 I = 0; I < Count; ++I)
        {
            FDentVert& V = Skin.Verts[I];
            const FVector4f Z = Tan.VertexTangentZ(I);
            V.P = Turned(Pos.VertexPosition(I)) + S->Offset;
            V.N = Turned(FVector3f(Z.X, Z.Y, Z.Z)); V.T = Turned(FVector3f(Tan.VertexTangentX(I)));
            V.Sign = Z.W < 0.f ? -1.f : 1.f;
            for (int32 K = 0; K < Skin.Uvs; ++K) V.Uv[K] = Tan.GetVertexUV(I, K);
            V.Ink = S->bInk ? Col.VertexColor(I) : FColor::White;
            V.Part = Shell;
        }
        for (const FStaticMeshSection& Section : Lod.Sections)
            for (uint32 I = 0; I < Section.NumTriangles; ++I)
            {
                FDentTri T;
                for (int32 K = 0; K < 3; ++K) T.V[K] = int32(Index[Section.FirstIndex + I * 3 + K]);
                T.Slot = Section.MaterialIndex;
                Skin.Tris.Add(T);
            }
        if (S->Piece == 0) Sort(Skin, S->Frame);
        Survey(Skin, [&Skin](int32 I) { return Skin.Verts[I].P; }, S->Tops);
        S->Balls.Reserve(Skin.Tris.Num());
        for (const FDentTri& T : Skin.Tris)
        {
            const FVector3f &A = Skin.Verts[T.V[0]].P, &B = Skin.Verts[T.V[1]].P, &C = Skin.Verts[T.V[2]].P, M = (A + B + C) / 3.f;
            S->Balls.Add(FVector4f(M, FMath::Sqrt(FMath::Max3(FVector3f::DistSquared(A, M), FVector3f::DistSquared(B, M), FVector3f::DistSquared(C, M))) + .01f));
        }
        // The rims of the windows: edges that belong to one triangle only.
        TMap<TPair<FIntVector, FIntVector>, int32> Seen;
        TArray<TPair<FVector3f, FVector3f>> Edges;
        TArray<int32> Panes;
        const auto KeyOf = [](const FVector3f& P) { return FIntVector(FMath::RoundToInt32(P.X * 20.f), FMath::RoundToInt32(P.Y * 20.f), FMath::RoundToInt32(P.Z * 20.f)); };
        int32 Counts[6] = {};
        for (FVector3f& Each : S->Middles) Each = FVector3f::ZeroVector;
        for (const FDentTri& T : Skin.Tris)
        {
            if (!Skin.Slots.IsValidIndex(T.Slot) || Skin.Slots[T.Slot] != Glass) continue;
            const FVector3f &A = Skin.Verts[T.V[0]].P, &B = Skin.Verts[T.V[1]].P, &C = Skin.Verts[T.V[2]].P, M = (A + B + C) / 3.f;
            const int32 Pane = PaneOf(M, Skin.Verts[T.V[0]].N, S->Piece, S->Frame.Roof);
            if (Pane < 0) continue;
            S->Middles[Pane] += M; ++Counts[Pane];
            S->Panes[Pane].Append({ A, B, C });
            const FVector3f* const Round[] = { &A, &B, &C, &A };
            for (int32 K = 0; K < 3; ++K)
            {
                const FIntVector P = KeyOf(*Round[K]), Q = KeyOf(*Round[K + 1]);
                const bool bTurn = Q.X < P.X || (Q.X == P.X && (Q.Y < P.Y || (Q.Y == P.Y && Q.Z < P.Z)));
                int32& At = Seen.FindOrAdd(bTurn ? TPair<FIntVector, FIntVector>(Q, P) : TPair<FIntVector, FIntVector>(P, Q), -1);
                if (At == -1) { At = Edges.Add({ *Round[K], *Round[K + 1] }); Panes.Add(Pane); }
                else if (At >= 0) { Panes[At] = -1; At = -2; }
            }
        }
        for (int32 I = 0; I < Edges.Num(); ++I) if (Panes[I] >= 0) S->Rims[Panes[I]].Add(Edges[I]);
        for (int32 I = 0; I < 6; ++I) if (Counts[I]) S->Middles[I] /= float(Counts[I]);
        S->bReady = true;
    });
}

bool UPalmDents::Bends(const FPalmCarMetal& Metal)
{
    if (!Metal.bBends) return false;
    for (int32 I = 0; I < 3; ++I)
    {
        const TSharedPtr<FSource> S = SourceOf(Metal, I);
        if (!S || S->bNone) return false;
    }
    return true;
}

namespace
{
/** How wide the thing is that touches this side of the car, and where its middle is: a row of short looks out of the car. */
void Feel(const APalmVehicle& Car, const FPalmCarMetal& Metal, const UPalmDents::FBlow& Blow, FPalmDent& D)
{
    const FTransform& Model = Metal.Model->GetComponentTransform();
    const FVector At = Model.InverseTransformPosition(Blow.At);
    const bool bEnd = Blow.Side < 2;
    const double Sign = Blow.Side == 0 || Blow.Side == 3 ? 1. : -1., Face = Sign * .5 * (bEnd ? Metal.Size.X : Metal.Size.Y), Span = .5 * (bEnd ? Metal.Size.Y : Metal.Size.X);
    const FVector Out = Model.TransformVectorNoScale(bEnd ? FVector(Sign, 0., 0.) : FVector(0., Sign, 0.));
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmDents), false, &Car);
    if (Car.GetDriverCharacter()) Query.AddIgnoredActor(Car.GetDriverCharacter());
    const FCollisionResponseParams Answers(Metal.Hull->GetCollisionResponseToChannels());
    constexpr int32 Looks = 33;
    float Gaps[Looks];
    float Least = 1.e6f;
    for (const double Z : { FMath::Clamp(At.Z, 28., .42 * Metal.Size.Z), 34., 60. })
    {
        for (int32 I = 0; I < Looks; ++I)
        {
            const double Along = Span * (2. * I / (Looks - 1.) - 1.) * .985;
            const FVector From = Model.TransformPosition(bEnd ? FVector(Face, Along, Z) : FVector(Along, Face, Z)) - Out * 30.;
            FHitResult Met;
            Gaps[I] = 1.e6f;
            if (!Car.GetWorld()->LineTraceSingleByChannel(Met, From, From + Out * 100., Metal.Hull->GetCollisionObjectType(), Query, Answers)) continue;
            if (Blow.Thing && Met.GetActor() != Blow.Thing) continue;
            Gaps[I] = Met.bStartPenetrating ? 0.f : float(Met.Distance);
            Least = FMath::Min(Least, Gaps[I]);
        }
        if (Least < 1.e5f) break;
    }
    const double Where = bEnd ? At.Y : At.X;
    double Middle = Where;
    D.Half = Blow.bScrape ? 40.f : 15.f;
    if (Least < 1.e5f)
    {
        // The stretch of them that stands as near as the nearest: from the look that is closest to the blow outwards.
        int32 Near = 0;
        for (int32 I = 1; I < Looks; ++I)
            if (FMath::Abs(Span * (2. * I / (Looks - 1.) - 1.) - Where) + (Gaps[I] < Least + 14.f ? 0. : 1.e5) < FMath::Abs(Span * (2. * Near / (Looks - 1.) - 1.) - Where) + (Gaps[Near] < Least + 14.f ? 0. : 1.e5)) Near = I;
        int32 Lo = Near, Hi = Near;
        while (Lo > 0 && Gaps[Lo - 1] < Least + 14.f) --Lo;
        while (Hi < Looks - 1 && Gaps[Hi + 1] < Least + 14.f) ++Hi;
        const double Step = 2. * Span / (Looks - 1.);
        Middle = Span * (double(Lo + Hi) / (Looks - 1.) - 1.);
        D.Half = float(FMath::Max(9., .5 * (Hi - Lo) * Step + .35 * Step));
        if (Lo == 0) { D.Half += 6.f; Middle -= 6.; }
        if (Hi == Looks - 1) { D.Half += 6.f; Middle += 6.; }
    }
    D.At = FVector3f(bEnd ? FVector(Face, Middle, At.Z) : FVector(Middle, Face, At.Z));
    D.In = bEnd ? FVector3f(float(-Sign), 0.f, 0.f) : FVector3f(0.f, float(-Sign), 0.f);
    D.Low = 0.f; D.High = 220.f;
    if (const APalmVehicle* const Other = Cast<APalmVehicle>(Blow.Thing))
    {
        // Its bumper, and what stands above that gives way sooner.
        const FPalmCarMetal Theirs = UPalmCarWreck::MetalOf(const_cast<APalmVehicle&>(*Other));
        D.Low = 24.f; D.High = float(FMath::Clamp(.47 * Theirs.Size.Z, 56., 100.));
    }
    else if (Least < 1.e5f)
    {
        // How high it stands there, and whether there is air below it.
        float Top = -1.f, Foot = 1.e6f;
        for (float Z = 16.f; Z < 170.f; Z += 11.f)
        {
            const FVector From = Model.TransformPosition(bEnd ? FVector(Face, Middle, Z) : FVector(Middle, Face, Z)) - Out * 30.;
            FHitResult Met;
            if (!Car.GetWorld()->LineTraceSingleByChannel(Met, From, From + Out * (Least + 24.), Metal.Hull->GetCollisionObjectType(), Query, Answers) || (Blow.Thing && Met.GetActor() != Blow.Thing)) continue;
            Top = FMath::Max(Top, Z + 6.f); Foot = FMath::Min(Foot, Z - 6.f);
        }
        if (Top > 0.f) { D.High = Top > 160.f ? 220.f : FMath::Max(Top, 30.f); D.Low = Foot < 12.f ? 0.f : FMath::Min(Foot, 60.f); }
    }
}
}

bool UPalmDents::Take(APalmVehicle& Car, const FBlow& Blow)
{
    const FPalmCarMetal Metal = UPalmCarWreck::MetalOf(Car);
    if (!Metal.bBends) UPalmCarPane::Take(Car, Metal, Blow);            // its metal stays as it is, but the panes of the Calima crack where they were hit
    if (!Metal.Model || !Metal.Hull || !Metal.bBends || UPalmCarWreck::Reshaped(Car)) return false;
    FOne* One = Of(Car);
    if (!One)
    {
        if (Cars.Num() >= 60)
        {
            const TSharedPtr<FOne> Oldest = Cars[0];
            Undress(*Oldest, false);
            Cars.Remove(Oldest);
        }
        const TSharedPtr<FOne> New = MakeShared<FOne>();
        New->Car = &Car;
        Cars.Add(New);
        One = New.Get();
    }
    const FTransform& Model = Metal.Model->GetComponentTransform();
    FPalmDent D;
    D.Side = Blow.Side; D.Force = Blow.Dose;
    D.Seed = uint32(One->Stamp * 7919u + Car.GetUniqueID() * 31u);
    if (Blow.bShot)
    {
        D.Kind = FPalmDent::Hole;
        D.At = FVector3f(Model.InverseTransformPosition(Blow.At));
        D.In = FVector3f(Model.InverseTransformVectorNoScale(Blow.In).GetSafeNormal());
        D.Deep = 1.1f; D.Half = 2.f; D.Rub = 1.f;
        FVector3f Place, Face;
        uint8 Kind = Other;
        int32 Pane = -1;
        if (Strike(One, Metal, Blow.At, Blow.In, Place, Face, Kind, Pane))
        {
            D.At = Place; D.In = -Face;
            if (Pane >= 0)
            {
                // A small hole with a ring of cracks. The fifth is too much for a side window.
                if (One->Stage[Pane] < 2)
                {
                    FOne::FStar& Star = One->Stars.AddDefaulted_GetRef();
                    Star.At = Place; Star.Out = Face; Star.Reach = 11.f + float(D.Seed % 5u); Star.Level = .8f; Star.Pane = uint8(Pane); Star.bShot = true;
                    if (++One->Shots[Pane] >= (Pane < 2 ? 9 : 5)) Fall(*One, Car, Metal, Pane);
                    UE_LOG(LogTemp, Display, TEXT("PALM_CRASH shot car=%s glass pane=%d at=(%.0f,%.0f,%.0f) holes=%d gone=%d"), *Car.GetName(), Pane, Place.X, Place.Y, Place.Z, One->Shots[Pane], One->Stage[Pane] == 2 ? 1 : 0);
                }
                Make(*One, Car);
                return true;
            }
        }
    }
    else if (Blow.bBlast)
    {
        const FVector At = Model.InverseTransformPosition(Blow.At);
        const bool bEnd = Blow.Side < 2;
        const double Sign = Blow.Side == 0 || Blow.Side == 3 ? 1. : -1.;
        D.At = FVector3f(bEnd ? FVector(Sign * .5 * Metal.Size.X, .5 * At.Y, .4 * Metal.Size.Z) : FVector(.7 * At.X, Sign * .5 * Metal.Size.Y, .4 * Metal.Size.Z));
        D.In = bEnd ? FVector3f(float(-Sign), 0.f, 0.f) : FVector3f(0.f, float(-Sign), 0.f);
        D.Half = float(.3 * (bEnd ? Metal.Size.Y : .7 * Metal.Size.X)); D.Low = 25.f; D.High = float(.5 * Metal.Size.Z);
        D.Deep = 22.f * FMath::Pow(FMath::Clamp(Blow.Dose, 0.f, 1.f), .62f); D.Rub = .35f;
    }
    else
    {
        Feel(Car, Metal, Blow, D);
        const float Narrow = 1.f - FMath::Clamp((D.Half - 28.f) / 60.f, 0.f, 1.f), Full = FMath::Clamp(float(Metal.Size.X) * .115f, 28.f, 65.f);
        if (Blow.bScrape)
        {
            D.Kind = FPalmDent::Scrape;
            const float Middle = Blow.Thing && Blow.Thing->IsA<APalmVehicle>() ? 52.f : float(.41 * Metal.Size.Z);
            D.Low = Middle - 8.f; D.High = Middle + 8.f;
            D.Deep = FMath::Clamp(1.1f + Blow.Along / 900.f + Blow.Closing / 260.f, 1.2f, 3.6f); D.Rub = FMath::Clamp(.55f + Blow.Along / 1800.f, .55f, 1.f);
        }
        else
        {
            D.Deep = FMath::Pow(FMath::Clamp(Blow.Dose, 0.f, 1.f), .62f) * Full * (Blow.Side < 2 ? FMath::Lerp(.92f, 1.08f, Narrow) : FMath::Lerp(1.05f, .74f, Narrow));        // a door has less behind it than a nose
            D.Rub = FMath::Clamp(.35f + 1.1f * FMath::Sqrt(Blow.Dose), 0.f, 1.f);
        }
    }
    // The same place again: one dent, and a deeper one. Anywhere else it is another.
    FPalmDent* Same = nullptr;
    for (FPalmDent& Each : One->Dents)
    {
        if (Each.Kind != D.Kind || Each.Side != D.Side || D.Kind == FPalmDent::Hole) continue;
        const float Off = D.Side < 2 ? FMath::Abs(Each.At.Y - D.At.Y) : FMath::Abs(Each.At.X - D.At.X);
        if (Off < (D.Kind == FPalmDent::Scrape ? Each.Half + D.Half + 15.f : .55f * (Each.Half + D.Half))) { Same = &Each; break; }
    }
    if (Same && D.Kind == FPalmDent::Scrape)
    {
        const float Lo = FMath::Min(Same->At.X - Same->Half, D.At.X - D.Half), Hi = FMath::Max(Same->At.X + Same->Half, D.At.X + D.Half);
        const bool bMore = Hi - Lo > 2.f * Same->Half + 4.f || D.Deep > Same->Deep + .2f;
        Same->At.X = .5f * (Lo + Hi); Same->Half = .5f * (Hi - Lo);
        Same->Deep = FMath::Max(Same->Deep, D.Deep); Same->Rub = FMath::Max(Same->Rub, D.Rub);
        if (!bMore) return Panes(Car);
    }
    else if (Same)
    {
        const float Share = D.Deep / FMath::Max(.1f, D.Deep + Same->Deep), Most = D.Side < 2 ? 78.f : 42.f;
        Same->At = FMath::Lerp(Same->At, D.At, Share);
        Same->Half = FMath::Max(Same->Half * (1.f - .3f * Share), D.Half);
        Same->Low = FMath::Min(Same->Low, D.Low); Same->High = FMath::Max(Same->High, D.High);
        Same->Deep = FMath::Min(Most, FMath::Sqrt(FMath::Square(Same->Deep) + FMath::Square(D.Deep)));
        Same->Rub = FMath::Max(Same->Rub, D.Rub); Same->Force = FMath::Min(1.f, Same->Force + D.Force);
        D = *Same;
    }
    else
    {
        const auto Many = [One](bool bHoles) { int32 N = 0; for (const FPalmDent& Each : One->Dents) N += (Each.Kind == FPalmDent::Hole) == bHoles; return N; };
        const bool bHole = D.Kind == FPalmDent::Hole;
        if (Many(bHole) >= (bHole ? MostHoles : MostDents))
        {
            int32 Least = INDEX_NONE;           // the shallowest makes room; of the holes the oldest
            for (int32 I = 0; I < One->Dents.Num(); ++I)
                if ((One->Dents[I].Kind == FPalmDent::Hole) == bHole && (Least == INDEX_NONE || One->Dents[I].Deep < One->Dents[Least].Deep)) Least = I;
            One->Dents.RemoveAt(Least);
        }
        One->Dents.Add(D);
    }
    // Hard enough at a corner, the bumper lets go there and hangs from the other end.
    if (D.Kind == FPalmDent::Crush && D.Side < 2 && D.Deep > 17.f)
    {
        const float Off = D.At.Y / float(.5 * Metal.Size.Y);
        if (One->Drop[D.Side] <= 0.f) One->Loose[D.Side] = FMath::Abs(Off) > .12f ? FMath::Sign(Off) : (D.Seed & 1u) ? 1.f : -1.f;
        One->Drop[D.Side] = FMath::Max(One->Drop[D.Side], FMath::Clamp((D.Deep - 13.f) / 18.f, 0.f, 1.f));
    }
    if (D.Kind == FPalmDent::Crush) One->Sunk[D.Side] = D.Deep;
    ++One->Stamp;
    One->Struck = GFrameCounter;
    // A burst of fire and a long scrape are drawn four times a second, a crash at once.
    One->Due = Blow.bScrape || Blow.bShot ? One->MadeAt + .25 : 0.;
    const bool bGlass = !Blow.bShot && Crack(*One, Car, Metal, D, Blow);
    UE_LOG(LogTemp, Display, TEXT("PALM_CRASH blow car=%s side=%d kind=%d at=(%.0f,%.0f,%.0f) half=%.0f up=%.0f..%.0f kmh=%.0f along_kmh=%.0f dose=%.3f deep=%.1f dents=%d%s drop=%.2f/%.2f bends=%d frame=%llu"),
        *Car.GetName(), int32(D.Side), int32(D.Kind), D.At.X, D.At.Y, D.At.Z, D.Half, D.Low, D.High, Blow.Closing * .036f, Blow.Along * .036f, Blow.Dose, D.Deep, One->Dents.Num(), Same ? TEXT(" same") : TEXT(""),
        One->Drop[0], One->Drop[1], One->From[0] || Bends(Metal) ? 1 : 0, (unsigned long long)GFrameCounter);
    Make(*One, Car);
    return bGlass || Panes(Car);
}

void UPalmDents::Rub(APalmVehicle& Car, uint8 Side, float X0, float X1, float Pace)
{
    const FPalmCarMetal Metal = UPalmCarWreck::MetalOf(Car);
    if (!Metal.Model || !Metal.Hull || !Metal.bBends || UPalmCarWreck::Reshaped(Car) || Side < 2 || X1 - X0 < 10.f) return;
    FOne* const One = Of(Car);
    if (!One) return;           // the blow that it began with was too weak to leave anything
    FPalmDent* D = One->Dents.FindByPredicate([Side, X0, X1](const FPalmDent& Each) { return Each.Kind == FPalmDent::Scrape && Each.Side == Side && Each.At.X - Each.Half < X1 + 60.f && Each.At.X + Each.Half > X0 - 60.f; });
    const float Hard = FMath::Clamp(.55f + Pace / 1800.f, .55f, 1.f);
    if (!D)
    {
        if (One->Dents.Num() >= MostDents) return;
        D = &One->Dents.AddDefaulted_GetRef();
        const float Sign = Side == 3 ? 1.f : -1.f, Middle = float(.41 * Metal.Size.Z);
        D->Kind = FPalmDent::Scrape; D->Side = Side; D->Seed = uint32(One->Stamp * 7919u + Car.GetUniqueID() * 31u);
        D->At = FVector3f(.5f * (X0 + X1), float(.5 * Sign * Metal.Size.Y), Middle); D->In = FVector3f(0.f, -Sign, 0.f);
        D->Half = .5f * (X1 - X0); D->Low = Middle - 8.f; D->High = Middle + 8.f;
        D->Deep = FMath::Clamp(1.1f + Pace / 900.f, 1.2f, 2.4f); D->Rub = Hard; D->Force = .02f;
    }
    else
    {
        const float Lo = FMath::Min(D->At.X - D->Half, X0), Hi = FMath::Max(D->At.X + D->Half, X1);
        if (Hi - Lo < 2.f * D->Half + 9.f) return;          // each step is another mesh
        D->At.X = .5f * (Lo + Hi); D->Half = .5f * (Hi - Lo); D->Rub = FMath::Max(D->Rub, Hard);
    }
    ++One->Stamp;
    One->Struck = GFrameCounter;
    One->Due = One->MadeAt + .2;
    UE_LOG(LogTemp, Display, TEXT("PALM_CRASH rub car=%s side=%d x=%.0f..%.0f kmh=%.0f deep=%.1f dents=%d frame=%llu"), *Car.GetName(), int32(Side), D->At.X - D->Half, D->At.X + D->Half, Pace * .036f, D->Deep, One->Dents.Num(), (unsigned long long)GFrameCounter);
    Make(*One, Car);
}

bool UPalmDents::Panes(const APalmVehicle& Car)
{
    const UPalmDents* const S = In(&Car);
    const FOne* const One = S ? S->Of(Car) : nullptr;
    return One && One->From[0] && One->From[0]->bReady && !One->From[0]->bNone;
}
bool UPalmDents::Fallen(const APalmVehicle& Car, int32 Door)
{
    const UPalmDents* const S = In(&Car);
    const FOne* const One = S ? S->Of(Car) : nullptr;
    return One ? One->Stage[Door + 1] == 2 : UPalmCarPane::Fallen(Car, Door);
}
void UPalmDents::Tell(APalmVehicle& Car, const FBlow& Blow)
{
    UPalmDents* const S = Car.GetWorld() ? Car.GetWorld()->GetSubsystem<UPalmDents>() : nullptr;
    if (!S || Blow.bShot) return;
    FPalmCrash New;
    New.Car = &Car; New.Thing = Blow.Thing;
    New.At = Blow.At; New.In = Blow.In;
    New.Closing = Blow.Closing; New.Along = Blow.Along; New.Dose = Blow.Dose; New.Side = Blow.Side;
    New.Frame = GFrameCounter;
    constexpr int32 Room = 32;
    if (S->Told.Num() < Room) S->Told.Add(New); else S->Told[int32(S->Tolds % uint32(Room))] = New;
    ++S->Tolds;
}
void UPalmDents::Since(const UObject* WorldContext, uint32& Seen, TFunctionRef<void(const FPalmCrash&)> Each)
{
    const UWorld* const World = WorldContext ? WorldContext->GetWorld() : nullptr;
    const UPalmDents* const S = World ? World->GetSubsystem<UPalmDents>() : nullptr;
    if (!S) return;
    for (uint32 I = FMath::Max(Seen, S->Tolds - FMath::Min(S->Tolds, uint32(S->Told.Num()))); I < S->Tolds; ++I) Each(S->Told[int32(I % 32u)]);
    Seen = S->Tolds;
}

bool UPalmDents::Strike(const FOne* One, const FPalmCarMetal& Metal, const FVector& At, const FVector& Way, FVector3f& Place, FVector3f& Face, uint8& Kind, int32& Pane)
{
    if (!Metal.Model || !Metal.bBends || Way.IsNearlyZero()) return false;
    const FTransform& Model = Metal.Model->GetComponentTransform();
    const FVector From = At - Way.GetSafeNormal() * 45.;
    const FVector3f ToCar(Model.InverseTransformPosition(From)), AlongCar(Model.InverseTransformVectorNoScale(Way).GetSafeNormal());
    float Best = 170.f;
    bool bAny = false;
    for (int32 I = 0; I < 3; ++I)
    {
        const TSharedPtr<FSource> S = One && One->From[I] ? One->From[I] : SourceOf(Metal, I);
        if (!S || S->bNone || !S->bReady) return false;
        // The metal is known as it is with the doors shut. A door that stands open is struck where it hangs, and what comes of it is told of the shut one.
        FVector3f O = ToCar, R = AlongCar;
        if (const UStaticMeshComponent* const Leaf = I > 0 ? Metal.Pieces[I] : nullptr; Leaf && PalmDoorAjar::Of(*Leaf) >= .03f)
        {
            const FTransform& Hangs = Leaf->GetComponentTransform();
            O = Turned(FVector3f(Hangs.InverseTransformPosition(From))) + S->Offset;
            R = Turned(FVector3f(Hangs.InverseTransformVectorNoScale(Way).GetSafeNormal()));
        }
        for (int32 Tri = 0; Tri < S->Balls.Num(); ++Tri)
        {
            const FVector4f& Ball = S->Balls[Tri];
            const FVector3f Off(Ball.X - O.X, Ball.Y - O.Y, Ball.Z - O.Z);
            const float Along = FVector3f::DotProduct(Off, R);
            if (Along < -Ball.W || Along > Best + Ball.W || Off.SizeSquared() - Along * Along > Ball.W * Ball.W) continue;
            const FDentTri& T = S->Skin.Tris[Tri];
            const FVector3f &A = S->Skin.Verts[T.V[0]].P, E1 = S->Skin.Verts[T.V[1]].P - A, E2 = S->Skin.Verts[T.V[2]].P - A, P = FVector3f::CrossProduct(R, E2);
            const float Det = FVector3f::DotProduct(E1, P);
            if (FMath::Abs(Det) < 1.e-6f) continue;
            const FVector3f To = O - A;
            const float U = FVector3f::DotProduct(To, P) / Det;
            if (U < 0.f || U > 1.f) continue;
            const FVector3f Q = FVector3f::CrossProduct(To, E1);
            const float V = FVector3f::DotProduct(R, Q) / Det, Far = FVector3f::DotProduct(E2, Q) / Det;
            if (V < 0.f || U + V > 1.f || Far < 0.f || Far > Best) continue;
            const FVector3f N = S->Skin.Verts[T.V[0]].N;
            if (FVector3f::DotProduct(N, R) > 0.f) continue;            // seen from behind
            const uint8 Made = S->Skin.Slots.IsValidIndex(T.Slot) ? S->Skin.Slots[T.Slot] : uint8(Other);
            const int32 Window = Made == Glass ? PaneOf(A + (E1 + E2) / 3.f, N, I, S->Frame.Roof) : -1;
            if (Window >= 0 && One && One->Stage[Window] == 2) continue;          // through the hole
            bAny = true; Best = Far; Place = O + R * Far; Face = N; Kind = Made; Pane = Window;
        }
    }
    return bAny;
}
bool UPalmDents::OnGlass(const APalmVehicle& Car, const FVector& At, const FVector& Way)
{
    UPalmDents* const S = In(&Car);
    const FPalmCarMetal Metal = UPalmCarWreck::MetalOf(Car);
    FVector3f Place, Face;
    uint8 Kind = Other;
    int32 Pane = -1;
    if (S && !Metal.bBends) return UPalmCarPane::OnGlass(Car, Metal, At, Way);
    return S && S->Strike(S->Of(Car), Metal, At, Way, Place, Face, Kind, Pane) && Pane >= 0;
}

// First the pane cracks from the place that is next to the blow; the next blow brings it down. A side window that is pushed in or hit very hard goes at once.
bool UPalmDents::Crack(FOne& One, APalmVehicle& Car, const FPalmCarMetal& Metal, const FPalmDent& D, const FBlow& Blow)
{
    if (!One.From[0] && Bends(Metal)) for (int32 I = 0; I < 3; ++I) { One.From[I] = SourceOf(Metal, I); One.Pieces[I] = Metal.Pieces[I]; }
    for (const TSharedPtr<FSource>& Each : One.From) if (!Each || Each->bNone || !Each->bReady) return false;
    if (D.Kind != FPalmDent::Crush) return true;
    const double Time = GetWorld()->GetTimeSeconds();
    for (int32 Pane = 0; Pane < 6; ++Pane)
    {
        const FSource& From = *One.From[Pane == 2 ? 1 : Pane == 3 ? 2 : 0];
        if (One.Stage[Pane] == 2 || From.Panes[Pane].Num() == 0) continue;
        const FVector3f Middle = From.Middles[Pane];
        const bool bSide = Pane > 1;
        float Felt = 0.f, Pushed = 0.f;
        if (Blow.bBlast) Felt = Blow.Dose * 1.2f;
        else if (D.Side < 2) Felt = Pane == int32(D.Side) ? Blow.Dose : bSide ? .3f * Blow.Dose : 0.f;
        else if (bSide && (Middle.Y < 0.f) == (D.Side == 2))
        {
            const float Off = FMath::Max(0.f, FMath::Abs(Middle.X - D.At.X) - D.Half - 45.f);
            Felt = 2.2f * Blow.Dose * FMath::Exp(-Off / 45.f);
            if (Off < 20.f && D.High > Middle.Z - 8.f) Pushed = D.Deep;
        }
        if (Felt < .1f && Pushed < 6.f) continue;
        const bool bCracked = One.Stage[Pane] == 1 && Time - One.CrackedAt[Pane] > .35;
        if (bCracked || Pushed > 6.f || (bSide && Felt > .5f) || (Blow.bBlast && Felt > .27f)) { Fall(One, Car, Metal, Pane, Blow.bBlast ? FVector::ZeroVector : Blow.In.GetSafeNormal2D()); continue; }
        if (One.Stage[Pane] == 1) continue;
        // From the edge that is next to the blow, a little inwards.
        FVector Looks = FVector::ZeroVector;
        const auto Nearest = [&From, Pane, &Looks](const FVector3f& P)
        {
            FVector Best = FVector(P);
            double Least = UE_BIG_NUMBER;
            for (int32 I = 0; I + 2 < From.Panes[Pane].Num(); I += 3)
            {
                const FVector At = FMath::ClosestPointOnTriangleToPoint(FVector(P), FVector(From.Panes[Pane][I]), FVector(From.Panes[Pane][I + 1]), FVector(From.Panes[Pane][I + 2]));
                if (const double Off = FVector::DistSquared(At, FVector(P)); Off < Least)
                {
                    Least = Off; Best = At;
                    Looks = FVector::CrossProduct(FVector(From.Panes[Pane][I + 1] - From.Panes[Pane][I]), FVector(From.Panes[Pane][I + 2] - From.Panes[Pane][I])).GetSafeNormal();
                }
            }
            return FVector3f(Best);
        };
        FOne::FStar& Star = One.Stars.AddDefaulted_GetRef();
        Star.At = Nearest(FMath::Lerp(Nearest(D.At), Middle, .34f));
        Star.Out = FVector3f(FVector::DotProduct(Looks, FVector(Star.At) - FVector(0., 0., 40.)) < 0. ? -Looks : Looks);
        Star.Reach = FMath::Clamp(38.f + 120.f * Felt, 40.f, 105.f); Star.Level = FMath::Clamp(.4f + Felt, .4f, .98f); Star.Pane = uint8(Pane);
        One.Stage[Pane] = 1; One.CrackedAt[Pane] = Time;
        const FVector World = Metal.Model->GetComponentTransform().TransformPosition(FVector(Star.At));
        if (One.Rang != GFrameCounter) UPalmSound::Play(this, TEXT("impact_glass"), World, .5f + .4f * Star.Level, .82f);         // several panes make one noise
        One.Rang = GFrameCounter;
        UE_LOG(LogTemp, Display, TEXT("PALM_CRASH glass car=%s pane=%d cracked at=(%.0f,%.0f,%.0f) reach=%.0f level=%.2f"), *Car.GetName(), Pane, Star.At.X, Star.At.Y, Star.At.Z, Star.Reach, Star.Level);
    }
    return true;
}

void UPalmDents::Fall(FOne& One, APalmVehicle& Car, const FPalmCarMetal& Metal, int32 Pane, const FVector& Into)
{
    const FSource& From = *One.From[Pane == 2 ? 1 : Pane == 3 ? 2 : 0];
    One.Stage[Pane] = 2;
    One.Gone |= 1 << Pane;
    ++One.Stamp;
    One.Struck = GFrameCounter; One.Due = 0.;
    One.Stars.RemoveAll([Pane](const FOne::FStar& Each) { return Each.Pane == Pane; });
    // Crumbs come down along the whole of it, most to the outside, and go on with the car.
    const FTransform& Model = Metal.Model->GetComponentTransform();
    TArray<FVector, TInlineAllocator<12>> Spots;
    const int32 Tris = From.Panes[Pane].Num() / 3;
    for (int32 I = 0; I < 12 && Tris > 0; ++I)
    {
        const int32 T = FMath::RandHelper(Tris) * 3;
        float U = FMath::FRand(), V = FMath::FRand();
        if (U + V > 1.f) { U = 1.f - U; V = 1.f - V; }
        const FVector3f &A = From.Panes[Pane][T], &B = From.Panes[Pane][T + 1], &C = From.Panes[Pane][T + 2];
        Spots.Add(Model.TransformPosition(FVector(A + (B - A) * U + (C - A) * V)));
    }
    const FVector Out = Model.TransformVectorNoScale(Pane == 0 ? FVector(1., 0., 0.) : Pane == 1 ? FVector(-1., 0., 0.) : FVector(0., From.Middles[Pane].Y < 0.f ? -1. : 1., 0.));
    FVector Goes = Car.GetActorForwardVector() * double(Car.GetSignedSpeed());
    if (const double Against = -FVector::DotProduct(Goes, Into); Against > 0.) Goes += Into * (.85 * Against);
    if (UPalmCrashFx* const Fx = UPalmCrashFx::In(this)) Fx->Pane(Spots, Out, Goes, Car);
    if (One.Rang != GFrameCounter) UPalmSound::Play(this, TEXT("glass_break"), Model.TransformPosition(FVector(From.Middles[Pane])), .8f, Pane < 2 ? .92f : 1.06f);
    One.Rang = GFrameCounter;
    UE_LOG(LogTemp, Display, TEXT("PALM_CRASH glass car=%s pane=%d fallen crumbs_from=%d frame=%llu"), *Car.GetName(), Pane, Spots.Num(), (unsigned long long)GFrameCounter);
}

bool UPalmDents::Stars(const APalmVehicle& Car, int32 Piece, FPalmDish (&Out)[4])
{
    const UPalmDents* const S = In(&Car);
    const FOne* const One = S ? S->Of(Car) : nullptr;
    if (!One || !Panes(Car) || Piece > 2) return false;
    int32 Next = 0;
    // Blows first, then the latest bullets.
    for (int32 Round = 0; Round < 2; ++Round)
        for (int32 I = One->Stars.Num() - 1; I >= 0 && Next < 4; --I)
        {
            const FOne::FStar& Star = One->Stars[I];
            if (Star.bShot != (Round == 1) || (Star.Pane == 2 ? 1 : Star.Pane == 3 ? 2 : 0) != Piece) continue;
            FPalmDish& Dish = Out[Next++];
            Dish.Centre = FVector(One->bShaped ? One->Bend.Of(Star.At, Shell) : Star.At); Dish.Push = FVector(Star.Out);          // which way the pane looks there
            Dish.Radius = Star.Reach; Dish.Level = (Star.bShot ? 2.f : 1.f) + FMath::Clamp(Star.Level, .05f, .98f);
        }
    return true;
}

namespace
{
/** A pane that has fallen out leaves teeth in its frame. */
void Teeth(const TArray<TPair<FVector3f, FVector3f>>& Rim, const FVector3f& Middle, int32 Slot, uint32 Seed, FSkin& Skin)
{
    FRandomStream Rng(int32(Seed) + 71);
    for (const TPair<FVector3f, FVector3f>& Edge : Rim)
    {
        const FVector3f Way = Edge.Value - Edge.Key;
        const float Long = Way.Size();
        const int32 Parts = FMath::Clamp(FMath::RoundToInt32(Long / 6.f), 1, 24);
        for (int32 I = 0; I < Parts; ++I)
        {
            if (Rng.FRand() < .38f) continue;
            const FVector3f A = Edge.Key + Way * (float(I) / Parts), B = Edge.Key + Way * (float(I + 1) / Parts), In = (Middle - (A + B) * .5f).GetSafeNormal();
            const FVector3f C = FMath::Lerp(A, B, Rng.FRandRange(.1f, .9f)) + In * (Rng.FRand() < .16f ? Rng.FRandRange(7.f, 15.f) : Rng.FRandRange(1.f, 5.5f));
            const FVector3f N = FVector3f::CrossProduct(B - A, C - A).GetSafeNormal(1.e-8f, FVector3f(0.f, 0.f, 1.f));
            for (int32 Face = 0; Face < 2; ++Face)
            {
                FDentTri T;
                T.Slot = Slot;
                const FVector3f* const Order[] = { &A, Face ? &C : &B, Face ? &B : &C };
                for (int32 K = 0; K < 3; ++K)
                {
                    FDentVert V;
                    V.P = *Order[K]; V.N = Face ? N : -N; V.T = Way.GetSafeNormal(1.e-8f, FVector3f(1.f, 0.f, 0.f));
                    for (FVector2f& Uv : V.Uv) Uv = FVector2f(.5f, .5f);
                    V.Ink = FColor::White; V.Sign = 1.f; V.Part = Shell;
                    T.V[K] = Skin.Verts.Add(V);
                }
                Skin.Tris.Add(T);
            }
        }
    }
}

TUniquePtr<FStaticMeshRenderData> Fill(const FSkin& Skin, const FVector3f& Offset, const FBend& Bend, bool bFineUv, bool bFineTangents)
{
    const int32 Count = Skin.Verts.Num();
    TUniquePtr<FStaticMeshRenderData> Data = MakeUnique<FStaticMeshRenderData>();
    Data->AllocateLODResources(1);
    FStaticMeshLODResources& Lod = Data->LODResources[0];
    FPositionVertexBuffer& Pos = Lod.VertexBuffers.PositionVertexBuffer;
    FStaticMeshVertexBuffer& Tan = Lod.VertexBuffers.StaticMeshVertexBuffer;
    FColorVertexBuffer& Col = Lod.VertexBuffers.ColorVertexBuffer;
    Tan.SetUseFullPrecisionUVs(bFineUv); Tan.SetUseHighPrecisionTangentBasis(bFineTangents);
    Pos.Init(Count); Tan.Init(Count, Skin.Uvs); Col.Init(Count);
    Lod.bHasColorVertexData = true;
    TArray<uint8> Painted;
    Painted.SetNumZeroed(Count);
    for (const FDentTri& T : Skin.Tris) if (Skin.Slots.IsValidIndex(T.Slot) && Skin.Slots[T.Slot] == Paint) for (const int32 V : T.V) Painted[V] = 1;
    ParallelFor(TEXT("PalmDents"), Count, 1024, [&](int32 I)
    {
        const FDentVert& V = Skin.Verts[I];
        const float E = V.Part == Bonnet ? .5f : 1.4f;          // the break in a bonnet is a line
        const FVector3f A = (V.T - V.N * FVector3f::DotProduct(V.T, V.N)).GetSafeNormal(1.e-8f, FVector3f(1.f, 0.f, 0.f)), B = FVector3f::CrossProduct(V.N, A);
        const FVector3f P = Bend.Of(V.P, V.Part);
        const FVector3f Da = Bend.Of(V.P + A * E, V.Part) - Bend.Of(V.P - A * E, V.Part), Db = Bend.Of(V.P + B * E, V.Part) - Bend.Of(V.P - B * E, V.Part);
        const FVector3f N = FVector3f::CrossProduct(Da, Db).GetSafeNormal(1.e-8f, V.N), T = (Da - N * FVector3f::DotProduct(Da, N)).GetSafeNormal(1.e-8f, A);
        const FVector3f Nz = Turned(N), Tx = Turned(T);
        Pos.VertexPosition(I) = Turned(P - Offset);
        Tan.SetVertexTangents(I, Tx, FVector3f::CrossProduct(Nz, Tx).GetSafeNormal() * V.Sign, Nz);
        for (int32 U = 0; U < Skin.Uvs; ++U) Tan.SetVertexUV(I, U, V.Uv[U]);
        FColor Ink = V.Ink;
        if (Painted[I])
        {
            const FVector3f Worn = Bend.Worn(V.P, V.N) * 255.f;          // white is whole: that is what a mesh without colours has
            Ink = FColor(255 - uint8(Worn.X + .5f), 255 - uint8(Worn.Y + .5f), 255 - uint8(Worn.Z + .5f), 255);
        }
        Col.VertexColor(I) = Ink;
    });
    TArray<uint32> Index;
    Index.Reserve(Skin.Tris.Num() * 3);
    for (int32 S = 0; S < Skin.Slots.Num(); ++S)
    {
        const int32 First = Index.Num();
        for (const FDentTri& T : Skin.Tris) if (T.Slot == S && T.V[0] != T.V[1] && T.V[1] != T.V[2] && T.V[2] != T.V[0]) Index.Append({ uint32(T.V[0]), uint32(T.V[1]), uint32(T.V[2]) });
        if (Index.Num() == First) continue;
        FStaticMeshSection& Section = Lod.Sections.AddDefaulted_GetRef();
        Section.MaterialIndex = S;
        Section.FirstIndex = First; Section.NumTriangles = (Index.Num() - First) / 3;
        Section.MinVertexIndex = 0; Section.MaxVertexIndex = Count - 1;
        Section.bEnableCollision = Section.bCastShadow = true;
    }
    Lod.IndexBuffer.SetIndices(Index, EIndexBufferStride::AutoDetect);
    FBox Box(ForceInit);
    for (int32 I = 0; I < Count; ++I) Box += FVector(Pos.VertexPosition(I));
    Data->Bounds = FBoxSphereBounds(Box);
    Data->ScreenSize[0].Default = 1.f;
    return Data;
}
}

// Cutting and bending the metal of a whole car takes ten to twenty milliseconds on one core and a few on all of them. It runs beside the game.
void UPalmDents::Make(FOne& One, APalmVehicle& Car)
{
    if (One.Built || One.bWaits || One.Stamp == One.Making) return;         // the last one is not on yet, or there is nothing new
    if (GetWorld()->GetTimeSeconds() < One.Due) return;
    const FPalmCarMetal Metal = UPalmCarWreck::MetalOf(Car);
    if (!One.From[0])
    {
        if (!Bends(Metal)) { One.Making = One.Worn = One.Stamp; return; }
        for (int32 I = 0; I < 3; ++I) { One.From[I] = SourceOf(Metal, I); One.Pieces[I] = Metal.Pieces[I]; }
    }
    for (const TSharedPtr<FSource>& Each : One.From) if (!Each->bReady) return;         // asked again in the next frame
    if (One.From[0]->bNone || One.From[1]->bNone || One.From[2]->bNone)
    {
        for (TSharedPtr<FSource>& Each : One.From) Each.Reset();
        One.Making = One.Worn = One.Stamp;
        return;
    }
    One.Making = One.Stamp;
    One.MadeAt = GetWorld()->GetTimeSeconds();
    One.Bend.Frame = One.From[0]->Frame;
    One.Bend.Dents = One.Dents;
    for (int32 I = 0; I < 2; ++I) { One.Bend.Drop[I] = One.Drop[I]; One.Bend.Loose[I] = One.Loose[I]; }
    One.Bend.Settle();
    One.Built = MakeShared<FBuilt>();
    One.Work = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Bend = One.Bend, Into = One.Built, Body = One.From[0], Left = One.From[1], Right = One.From[2], Gone = One.Gone, Seed = Car.GetUniqueID()]
    {
        const double T0 = FPlatformTime::Seconds();
        const TSharedPtr<FSource> From[] = { Body, Left, Right };
        int32 Counts[3] = {};
        uint8 Dark = 0;
        ParallelFor(3, [&](int32 I)
        {
            const FSource& S = *From[I];
            FSkin Skin = S.Skin;
            Cut(Skin, Bend);
            // Lamps in the dent are in pieces: a black hole with some splinters of the glass at its edge.
            int32 Whole[4] = {}, Broken[4] = {};
            const int32 Before = Skin.Tris.Num();
            for (int32 K = Before - 1; K >= 0; --K)
            {
                FDentTri& T = Skin.Tris[K];
                uint8 Kind = Skin.Slots.IsValidIndex(T.Slot) ? Skin.Slots[T.Slot] : uint8(Other);
                if (Kind != Glass && Kind != Lamp && Kind != LampGlass) continue;
                const FVector3f M = (Skin.Verts[T.V[0]].P + Skin.Verts[T.V[1]].P + Skin.Verts[T.V[2]].P) / 3.f;
                if (Kind == Glass)
                {
                    const int32 Pane = PaneOf(M, Skin.Verts[T.V[0]].N, I, Bend.Frame.Roof);
                    if (Pane >= 0) { if (Gone & (1 << Pane)) Skin.Tris.RemoveAtSwap(K, EAllowShrinking::No); continue; }
                    Kind = LampGlass;
                }
                const int32 Corner = (M.X > 0.f ? 0 : 2) + (M.Y < 0.f ? 0 : 1);
                ++Whole[Corner];
                const float Sunk = Bend.Pushed(M);
                if (Sunk < LampBreaks) continue;
                ++Broken[Corner];
                if (Kind == Lamp) { if (S.BlackSlot != INDEX_NONE) T.Slot = S.BlackSlot; }
                else if (Noise(M.X / 4.2f, M.Y / 4.2f, M.Z / 4.2f) < FMath::Lerp(-.25f, .3f, FMath::Min(1.f, (Sunk - LampBreaks) / 22.f))) Skin.Tris.RemoveAtSwap(K, EAllowShrinking::No);         // the harder, the less of it is left
            }
            for (int32 K = 0; K < 6; ++K)
                if ((Gone & (1 << K)) && S.Rims[K].Num()) Teeth(S.Rims[K], S.Middles[K], Skin.Slots.IndexOfByKey(uint8(Glass)), Seed + K, Skin);
            if (I == 0) for (int32 K = 0; K < 4; ++K) if (Broken[K] > 0 && Broken[K] * 5 > Whole[K] * 2) Dark |= 1 << K;
            Counts[I] = Skin.Tris.Num();
            Into->Data[I] = Fill(Skin, S.Offset, Bend, S.bFineUv, S.bFineTangents);
            const FPositionVertexBuffer& Final = Into->Data[I]->LODResources[0].VertexBuffers.PositionVertexBuffer;
            Survey(Skin, [&Final, &S](int32 V) { return Turned(Final.VertexPosition(V)) + S.Offset; }, Into->Tops[I]);
        });
        Into->Tris = Counts[0] + Counts[1] + Counts[2];
        Into->Dark = Dark;
        Into->Ms = (FPlatformTime::Seconds() - T0) * 1000.;
    }, UE::Tasks::ETaskPriority::High);
}

// true: the car has it on.
bool UPalmDents::Wear(FOne& One, APalmVehicle& Car)
{
    if (!One.bWaits)
    {
        for (int32 I = 0; I < 3; ++I)
        {
            UStaticMeshComponent* const Piece = One.Pieces[I].Get();
            UStaticMesh* const Was = One.From[I]->Mesh.Get();
            if (!Piece || !Was || !One.Built->Data[I]) continue;
            One.Tops[I] = MoveTemp(One.Built->Tops[I]);
            UStaticMesh* const Mesh = NewObject<UStaticMesh>(this, NAME_None, RF_Transient);
            Mesh->NeverStream = Mesh->bDoFastBuild = true;
            Mesh->SetRenderData(MoveTemp(One.Built->Data[I]));
            Mesh->SetStaticMaterials(Was->GetStaticMaterials());
            FStaticMeshRenderData& Data = *Mesh->GetRenderData();
#if WITH_EDITOR
            for (int32 S = 0; S < Data.LODResources[0].Sections.Num(); ++S) Mesh->GetSectionInfoMap().Set(0, S, FMeshSectionInfo(Data.LODResources[0].Sections[S].MaterialIndex));      // InitResources puts these over what the sections say
#endif
            if (Mesh->bSupportRayTracing) Data.InitializeRayTracingRepresentationFromRenderingLODs();
            Mesh->InitResources();
            Mesh->CalculateExtendedBounds();
            Mesh->SetBodySetup(Was->GetBodySetup());            // what stops a bullet stays as it was
            One.Next[I].Reset(Mesh);
            // The engine draws nothing of a piece until the pipelines for its skin are there: somebody else tries it on first.
            UStaticMeshComponent* Trial = One.Trial[I].Get();
            if (!Trial)
            {
                Trial = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
                Trial->SetMobility(EComponentMobility::Movable);
                Trial->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Trial->SetCanEverAffectNavigation(false);
                One.Trial[I] = Trial;
            }
            Trial->OverrideMaterials = Piece->OverrideMaterials;
            Trial->SetStaticMesh(Mesh);
        }
        One.bWaits = true;
    }
    for (const TWeakObjectPtr<UStaticMeshComponent>& Trial : One.Trial) if (Trial.IsValid() && Trial->IsPSOPrecaching()) return false;
    One.bWaits = false;
    One.bShaped = true;
    One.Dark = One.Built->Dark;
    One.Worn = One.Making;
    for (int32 I = 0; I < 3; ++I)
        if (UStaticMeshComponent* const Piece = One.Pieces[I].Get(); Piece && One.Next[I])
        {
            Retire(Piece->GetStaticMesh());
            Piece->SetStaticMesh(One.Next[I].Get());
            One.Next[I].Reset();
        }
    Rest(One, UPalmCarWreck::MetalOf(Car));
    UPalmCarWreck::Redraw(Car);
    UE_LOG(LogTemp, Display, TEXT("PALM_CRASH shaped car=%s dents=%d tris=%d ms=%.1f frames_late=%llu dark=%d gone=%d"), *Car.GetName(), One.Bend.Dents.Num(), One.Built->Tris, One.Built->Ms,
        (unsigned long long)(GFrameCounter - One.Struck), int32(One.Dark), int32(One.Gone));
    One.Built.Reset();
    return true;
}

// Small things that are fixed to the body, a number plate, go with the metal under them as a whole.
void UPalmDents::Rest(FOne& One, const FPalmCarMetal& Metal)
{
    TArray<TPair<FVector, FTransform>, TInlineAllocator<8>> Went;
    const auto Carry = [&One, &Went](UStaticMeshComponent* Thing, const FTransform& Parent)
    {
        if (!Thing || !Thing->GetStaticMesh()) return;
        const FBoxSphereBounds Local = Thing->GetStaticMesh()->GetBounds();
        const auto* Known = One.Moved.FindByPredicate([Thing](const auto& Each) { return Each.Key.Get() == Thing; });
        const FTransform Was = Known ? Known->Value : Thing->GetRelativeTransform(), Place = Was * Parent;
        const FVector Middle = Place.TransformPosition(Local.Origin);
        const FDentFrame& F = One.Bend.Frame;
        if (Local.SphereRadius > (Middle.X > .7 * F.Nose || Middle.X < .7 * F.Tail ? 130. : 60.)) return;
        if (!Known) One.Moved.Add({ Thing, Was });
        // What is fixed to the same place, a plate and the number on it, goes the same way.
        const auto* With = Went.FindByPredicate([&Middle](const auto& Each) { return FVector::DistSquared(Each.Key, Middle) < 900.; });
        if (!With)
        {
            const FVector3f P(Middle);
            const uint8 Part = PartAt(F, P);
            const FVector3f At = One.Bend.Of(P, Part);
            const FVector3f Ry = One.Bend.Of(P + FVector3f(0.f, 12.f, 0.f), Part) - One.Bend.Of(P - FVector3f(0.f, 12.f, 0.f), Part), Rz = One.Bend.Of(P + FVector3f(0.f, 0.f, 6.f), Part) - One.Bend.Of(P - FVector3f(0.f, 0.f, 6.f), Part);
            const FQuat Turn = FRotationMatrix::MakeFromYZ(FVector(Ry), FVector(Rz)).ToQuat();
            // It is flat and the metal under it no longer is: it stands off a little, or it would sink into the folds.
            const FVector Off = Part == Shell || FVector3f::DistSquared(P, At) < 1.f ? FVector::ZeroVector : Turn.RotateVector(FVector(Part == Nose ? 1.6 : -1.6, 0., 0.));
            With = &Went.Add_GetRef({ Middle, FTransform(-Middle) * FTransform(Turn, FVector(At) + Off) });
        }
        Thing->SetRelativeTransform(Place * With->Value * Parent.Inverse());
    };
    for (UStaticMeshComponent* const Extra : Metal.Extras) Carry(Extra, FTransform::Identity);
    if (const UStaticMeshComponent* const Body = Metal.Pieces[0])
        for (USceneComponent* const Child : Body->GetAttachChildren())
            if (UStaticMeshComponent* const Thing = Cast<UStaticMeshComponent>(Child); Thing && Thing->ComponentHasTag(Stiff)) { Carry(Thing, Body->GetRelativeTransform()); Thing->SetEvaluateWorldPositionOffset(false); }
}

void UPalmDents::Undress(FOne& One, bool bForGood)
{
    One.Work.Wait();
    for (int32 I = 0; I < 3; ++I)
    {
        if (UStaticMeshComponent* const Piece = One.Pieces[I].Get(); Piece && One.From[I] && Piece->GetStaticMesh() && Piece->GetStaticMesh()->GetOuter() == this)          // unless somebody has given it another body
        {
            Retire(Piece->GetStaticMesh());
            Piece->SetStaticMesh(One.From[I]->Mesh.Get());
        }
        if (UStaticMeshComponent* const Trial = One.Trial[I].Get()) Trial->DestroyComponent();
        Retire(One.Next[I].Get());
        One.Next[I].Reset();
    }
    for (const auto& Each : One.Moved) if (Each.Key.IsValid()) Each.Key->SetRelativeTransform(Each.Value);
    One.Moved.Reset();
    One.Built.Reset();
    const bool bWas = One.bShaped;
    One.bShaped = One.bWaits = false;
    One.Dark = 0;
    One.Making = One.Worn = 0;
    if (APalmVehicle* const Car = One.Car.Get(); Car && bWas && !bForGood) UPalmCarWreck::Redraw(*Car);
}

void UPalmDents::Retire(UStaticMesh* Mesh)
{
    if (!Mesh || Mesh->GetOuter() != this || UPalmCarWreck::In(this)) return;           // the wreck of that film reads the mesh later on
    const TSharedPtr<FOld> Old = MakeShared<FOld>();
    Old->Mesh.Reset(Mesh);
    Old->Since = GFrameCounter;
    Olds.Add(Old);
}
void UPalmDents::LetGo()
{
    for (int32 I = Olds.Num() - 1; I >= 0; --I)
    {
        FOld& Old = *Olds[I];
        if (GFrameCounter < Old.Since + 12) continue;           // the renderer may still have it in its hands
        if (!Old.bReleased) { Old.Mesh->ReleaseResources(); Old.bReleased = true; Old.Since = GFrameCounter; }
        else if (Old.Mesh->ReleaseResourcesFence.IsFenceComplete()) { Old.Mesh->SetRenderData(nullptr); Olds.RemoveAtSwap(I); }
    }
}

void UPalmDents::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    UWorld* const World = GetWorld();
    LetGo();
    if (!GDents)
    {
        const TArray<TSharedPtr<FOne>> All = MoveTemp(Cars);
        Cars.Reset();
        for (const TSharedPtr<FOne>& Each : All)
        {
            Undress(*Each, true);
            if (APalmVehicle* const Car = Each->Car.Get()) UPalmCarWreck::Redraw(*Car);
        }
        return;
    }
    for (int32 I = Cars.Num() - 1; I >= 0; --I)
    {
        if (!Cars.IsValidIndex(I)) continue;
        const TSharedPtr<FOne> Held = Cars[I];           // drawing a car anew can find it whole again, and then it is off the list
        FOne& One = *Held;
        APalmVehicle* const Car = One.Car.Get();
        if (!Car) { One.Work.Wait(); Cars.RemoveAt(I); continue; }
        if (One.bShaped && One.Pieces[0].IsValid() && One.Pieces[0]->GetStaticMesh() && One.Pieces[0]->GetStaticMesh()->GetOuter() != this)
        {
            Undress(One, true);         // it is another car by now
            Cars.RemoveAt(I);
            continue;
        }
        if (One.bWaits || (One.Built && One.Work.IsCompleted())) Wear(One, *Car);
        if (One.Stamp != One.Making && One.Far < (One.bShaped ? ShapeUntil : ShapeAt)) Make(One, *Car);
        // The end of a bumper that hangs down goes along on the road.
        const int32 Hangs = One.Bend.Drop[0] > .55f ? 0 : One.Bend.Drop[1] > .55f ? 1 : -1;
        const double Pace = Hangs >= 0 && One.bShaped && One.Far < 4500.f ? Car->GetSignedSpeed() : 0.;
        if (UPalmCrashFx* const Fx = FMath::Abs(Pace) > 260. ? UPalmCrashFx::In(this) : nullptr)
        {
            const FDentFrame& F = One.Bend.Frame;
            const FVector3f End = One.Bend.Of(FVector3f(Hangs ? F.Tail + 8.f : F.Nose - 8.f, One.Bend.Loose[Hangs] * .84f * F.Half, F.Bumper[Hangs] + 1.f), Hangs ? Stern : Nose);
            if (USceneComponent* const Model = UPalmCarWreck::MetalOf(*Car).Model) Fx->Drag(Model, Model->GetComponentTransform().TransformPosition(FVector(End.X, End.Y, 2.)), Car->GetActorForwardVector() * Pace);
        }
    }
    const double Time = World->GetTimeSeconds();
    if (Time < NextLook) return;
    NextLook = Time + .4;
    for (const TSharedPtr<FSource>& Each : Sources)
        if (Each->Coming && Each->bReady) { Each->Coming->ReleaseHandle(); Each->Coming.Reset(); Each->Copy.Reset(); }          // it has been read
    const APlayerCameraManager* const Lens = UGameplayStatics::GetPlayerCameraManager(World, 0);
    if (!Lens) return;
    const FVector Eye = Lens->GetCameraLocation();
    const double Zoom = 1. / FMath::Max(.05, FMath::Tan(FMath::DegreesToRadians(.5 * double(Lens->GetFOVAngle()))));
    int32 On = 0;
    for (const TSharedPtr<FOne>& Each : Cars)
    {
        const APalmVehicle* const Car = Each->Car.Get();
        Each->Far = Car ? float(FVector::Dist(Car->GetActorLocation(), Eye) / FMath::Max(1., Zoom)) : 1.e9f;
        On += Each->bShaped ? 1 : 0;
    }
    for (const TSharedPtr<FOne>& Each : TArray<TSharedPtr<FOne>>(Cars))
    {
        if (!Each->bShaped || Each->Built || Each->bWaits) continue;
        const bool bFarthest = On > MostShaped && !Cars.ContainsByPredicate([&Each](const TSharedPtr<FOne>& Other) { return Other->bShaped && Other->Far > Each->Far; });
        if (Each->Far > ShapeUntil || bFarthest) { Undress(*Each, false); --On; }
    }
    // Read what stands near, one body at a time.
    for (TActorIterator<APalmVehicle> It(World); It; ++It)
    {
        if (It->GetVehicleKind() != EPalmVehicleKind::Car || FVector::DistSquared(It->GetActorLocation(), Eye) > FMath::Square(5000.) || Of(**It)) continue;
        const int32 Known = Sources.Num();
        Bends(UPalmCarWreck::MetalOf(**It));
        if (Sources.Num() > Known) break;
    }
}

void UPalmDents::Deinitialize()
{
    for (const TSharedPtr<FOne>& Each : Cars) Each->Work.Wait();
    for (const TSharedPtr<FSource>& Each : Sources)
    {
        if (Each->Coming) Each->Coming->CancelHandle();
        Each->Coming.Reset();
        Each->Work.Wait();
    }
    Cars.Reset();
    Sources.Reset();
    Olds.Reset();
    Super::Deinitialize();
}
