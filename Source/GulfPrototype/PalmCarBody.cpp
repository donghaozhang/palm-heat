#include "PalmCarBody.h"
#include "PalmCalima.h"
#include "PalmCarPaint.h"
#include "PalmCarPart.h"
#include "PalmCarWreck.h"
#include "PalmCityState.h"
#include "PalmCrashFx.h"
#include "PalmDent.h"
#include "PalmMapBeachLook.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"
#include "PalmVehicleCabin.h"

#include "Algo/Find.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshResources.h"
#include "TextureResource.h"

#include "PalmGrid86.inl"
#include "PalmCarBodyShapes.inl"
#include "PalmCarBodyKits.inl"
#include "PalmCarBodyPlates.inl"

namespace PalmCarSkin
{
/** What each model has on top of the body that it shares with others. Share: how many of them; of two for one model the later goes first, and the rest stay as the body is. */
struct FKit { const TCHAR* Model; int32 Kind; uint32 What; float Share; };
const FKit Kits[] = {
    { TEXT("Ronin"), PalmCarShapes::Muscle, PalmCarShapes::Flares | PalmCarShapes::Chin | PalmCarShapes::Skirts, 1.f },
    { TEXT("Cabana"), PalmCarShapes::Muscle, PalmCarShapes::Panes | PalmCarShapes::Chin, 1.f },
    { TEXT("Meteora"), PalmCarShapes::Muscle, PalmCarShapes::Scoop | PalmCarShapes::Skirts, 1.f },
    { TEXT("Scythe"), PalmCarShapes::Muscle, PalmCarShapes::Louvres | PalmCarShapes::Flares | PalmCarShapes::Chin | PalmCarShapes::Skirts, 1.f },
    { TEXT("ThresherGT"), PalmCarShapes::Muscle, PalmCarShapes::Whale | PalmCarShapes::Flares | PalmCarShapes::Skirts, 1.f },
    { TEXT("VantaGT"), PalmCarShapes::Muscle, PalmCarShapes::Wing | PalmCarShapes::Chin | PalmCarShapes::Skirts, 1.f },
    { TEXT("Vespera"), PalmCarShapes::Muscle, PalmCarShapes::Vinyl, 1.f },
    { TEXT("Brisa"), PalmCarShapes::Sedan, PalmCarShapes::Lip, 1.f },
    { TEXT("Pico"), PalmCarShapes::Hatchback, PalmCarShapes::Lip | PalmCarShapes::Flares, .5f },
    { TEXT("Palmetto"), PalmCarShapes::Sedan, PalmCarShapes::Rack, .65f },
    { TEXT("Palmetto"), PalmCarShapes::Sedan, PalmCarShapes::Vinyl, .35f },
    { TEXT("GladesXL"), PalmCarShapes::SUV, PalmCarShapes::Rack, .6f },
    { TEXT("Drover"), PalmCarShapes::Pickup, PalmCarShapes::Bar, .7f },
    { TEXT("Packhorse"), PalmCarShapes::Pickup, PalmCarShapes::Bar, .4f },
};
constexpr int32 KitCount = UE_ARRAY_COUNT(Kits);

/** A second colour, as they left the dealers. Kind: 1 all below To, 2 three lines along the flanks, 3 over the bonnet and the roof, that far from the middle; Climb: how much the lines rise behind the cab. */
enum class EInk : uint8 { Bright, Black, Tone };
struct FBand { const TCHAR* Model; float Kind, From, To, Climb, Share; EInk Ink; };
const FBand Bands[] = {
    { TEXT("Cabana"), 2.f, 32.f, 50.f, 0.f, .6f, EInk::Bright },
    { TEXT("Meteora"), 3.f, 6.f, 24.f, 0.f, .75f, EInk::Tone },
    { TEXT("ThresherGT"), 3.f, -1.f, 41.f, 0.f, .6f, EInk::Black },
    { TEXT("VantaGT"), 1.f, -99.f, 34.f, 0.f, .8f, EInk::Black },
    { TEXT("Vespera"), 1.f, -99.f, 52.f, 0.f, .6f, EInk::Tone },
    { TEXT("Brisa"), 1.f, -99.f, 56.f, 0.f, .5f, EInk::Tone },
    { TEXT("Palmetto"), 1.f, -99.f, 56.f, 0.f, .3f, EInk::Tone },
    { TEXT("Pico"), 2.f, 28.f, 44.f, 0.f, .45f, EInk::Bright },
    { TEXT("GladesXL"), 1.f, -99.f, 80.f, 0.f, .6f, EInk::Tone },
    { TEXT("Drover"), 2.f, 88.f, 106.f, .12f, .6f, EInk::Bright },
};

/** One that can be told from the paint under it. */
FLinearColor InkOver(const FLinearColor& Paint, EInk Ink, float Luck)
{
    if (Ink == EInk::Black) return FLinearColor(.012f, .012f, .013f, 0.f);
    if (Ink == EInk::Tone) return Paint.GetLuminance() > .3f ? FLinearColor(Paint.R * .4f, Paint.G * .4f, Paint.B * .42f, 0.f) : FLinearColor(.72f, .64f, .48f, 0.f);
    const FLinearColor Sunset(.80f, .42f, .05f, 0.f), Lagoon(.04f, .40f, .42f, 0.f);        // the lines below the first are deeper: down to red, and down to navy
    const auto Apart = [&Paint](const FLinearColor& Other) { return FVector3f::Dist(FVector3f(Paint.R, Paint.G, Paint.B), FVector3f(Other.R, Other.G, Other.B)); };
    return Apart(Sunset) < .4f ? Lagoon : Apart(Lagoon) < .4f || Paint.GetLuminance() < .3f || Luck < .5f ? Sunset : Lagoon;
}
}

/** The small parts of one car, bent as its metal is. */
struct FPalmCarBent
{
    PalmCarShapes::FPart Parts[4];
    uint32 Shape = 0;
    UE::Tasks::FTask Work;
};

// The GT and hatch receive shaved mouldings. The sedan's rub rail is
// part of its base asset, not one of our bolt-on trim pieces.
namespace PalmCarSkin
{
constexpr int32 Smooth[] = { PalmCarShapes::Muscle, PalmCarShapes::Hatchback };
constexpr int32 ShapeCount = PalmCarShapes::CarCount + UE_ARRAY_COUNT(Smooth);
int32 TrimIndex(int32 Kind, int32 Plate)
{
    if (Plate >= PalmCarShapes::FirstClub && Plate < PalmCarShapes::NumbersOfOthers)
        for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Smooth)); ++I)
            if (Smooth[I] == Kind) return PalmCarShapes::CarCount + I;
    return Kind;
}
}

namespace PalmCoachwork { struct FShop; }

struct UPalmCarBody::FReady
{
    TSharedPtr<PalmCoachwork::FShop> Studio;
    PalmPicture::FSizes Prints[PalmGrid86::Count];
    TStrongObjectPtr<UTexture2D> Vinyl[PalmGrid86::Count];
    PalmCarShapes::FLevels Noise, Seams[Kinds];
    PalmCarShapes::FPart Parts[PalmCarSkin::ShapeCount][3], Kits[PalmCarSkin::KitCount];
    PalmCarShapes::FLevels Plates[PalmCarShapes::NumberCount];
    PalmCarShapes::FPart Holders[Kinds][2];
    double Ms = 0.;
};

namespace PalmCarSkin
{
int32 GCoat = 1, GBody = 1, GShape = 1;
float GNight = .02f, GCoatSky = 1.f;
FAutoConsoleVariableRef CVarCoat(TEXT("palm.CarCoat"), GCoat,
    TEXT("1 = the paint of the cars has a clear lacquer, dark gaps between the panels, dust and beads of rain; 0 = the paint as it was before."), ECVF_Default);
FAutoConsoleVariableRef CVarNight(TEXT("palm.CarCoat.Night"), GNight,
    TEXT("How much rougher the lacquer is at night: lit signs are mirrored with few dots, and the smoother it is, the more their edges look like stairs. 0 = as by day."), ECVF_Default);
FAutoConsoleVariableRef CVarSky(TEXT("palm.CarCoat.Sky"), GCoatSky,
    TEXT("The line between sky and street along the flanks by day, which the four per cent of a real lacquer lose in the sun: 1 = clear to see, 0 = none, as the engine has it."), ECVF_Default);
FAutoConsoleVariableRef CVarBody(TEXT("palm.CarBody"), GBody,
    TEXT("1 = the cars next to the camera have housings in their wheel arches, handles that stand out, rubbing strips and tail pipes, and number plates with numbers; 0 = none, as before."), ECVF_Default);
FAutoConsoleVariableRef CVarShape(TEXT("palm.CarShape"), GShape,
    TEXT("1 = models made of the same body have an outline of their own: a wing, louvres, wide arches, skirts, a scoop, a rack, a bar with lamps; 0 = they look alike, as before."), ECVF_Default);
FAutoConsoleCommandWithWorld CmdTell(TEXT("palm.CarBody.Status"), TEXT("One line in the log: how many cars have the new paint and which have the small parts now."),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World) { if (const UPalmCarBody* S = World ? World->GetSubsystem<UPalmCarBody>() : nullptr) S->Tell(); }));

// To see the outlines next to each other: a car of every one, from one point to another.
void Row(const TArray<FString>& Args, UWorld* World)
{
    if (!World || Args.Num() < 5) return;
    const TCHAR* const Row[] = { TEXT("Ronin"), TEXT("Meteora"), TEXT("Palmetto"), TEXT("Scythe"), TEXT("Pico"), TEXT("VantaGT"), TEXT("Brisa"), TEXT("ThresherGT"), TEXT("Drover"), TEXT("Vespera"), TEXT("GladesXL"), TEXT("Cabana") };
    const auto Number = [&Args](int32 I) { return FCString::Atod(*Args[I]); };
    FPalmCarPaint Colours;
    int32 Parked = 0;
    for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Row)); ++I)
    {
        FVector At = FMath::Lerp(FVector(Number(0), Number(1), 0.), FVector(Number(2), Number(3), 0.), I / double(UE_ARRAY_COUNT(Row) - 1));
        FHitResult Ground;
        if (World->LineTraceSingleByChannel(Ground, At + FVector(0., 0., 300.), At - FVector(0., 0., 300.), ECC_WorldStatic)) At.Z = Ground.ImpactPoint.Z;
        if (APalmVehicle* const Car = FPalmCarPaint::Park(*World, Row[I], At, Number(4))) { Colours.Dress(*Car); ++Parked; }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_CARBODY row cars=%d"), Parked);
}
FAutoConsoleCommandWithWorldAndArgs CmdRow(TEXT("palm.CarBody.Row"), TEXT("palm.CarBody.Row X0 Y0 X1 Y1 YAW: a car of every outline, from one point to the other, all of them facing that way."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Row));

constexpr int32 MostDressed = 5, FewDressed = 3;
constexpr double DressAt = 1700., UndressAt = 2100.;        // cm, as they look through a lens of ninety degrees
constexpr double ShadeAt = 700., ShadeUntil = 900.;         // nobody sees the shadow of a handle from further off
constexpr int32 MostKits = 12, FewKits = 7;
constexpr double KitAt = 7500., KitUntil = 9000., KitShadeAt = 1600., KitShadeUntil = 2000.;
constexpr int32 MostPlates = 10, FewPlates = 6;
constexpr double PlateAt = 7000., PlateUntil = 8400.;       // further off it is ten dots wide, and nobody sees it change with the blank one of the model
constexpr double Cut = 350.;        // cm in a frame: no camera flies that fast, it is another one
const TCHAR* const BodyKeys[] = { TEXT("pack:Sedan"), TEXT("pack:Muscle"), TEXT("pack:Hatchback"), TEXT("pack:Pickup"), TEXT("pack:SUV") };
const TCHAR* const Models[] = { TEXT("Palmetto"), TEXT("Cabana"), TEXT("Pico"), TEXT("Drover"), TEXT("GladesXL") };      // one that has the body
const TCHAR* const Dents[] = { TEXT("CrashC0"), TEXT("CrashC1"), TEXT("CrashC2"), TEXT("CrashC3"), TEXT("CrashD0"), TEXT("CrashD1"), TEXT("CrashD2"), TEXT("CrashD3") };
const TCHAR* const Colours[] = { TEXT("Car Paint Color"), TEXT("Band Color") };        // what a blast blackens, and what it dulls: UPalmCrashFx::Char
const TCHAR* const Dials[] = { TEXT("Car Paint Metallic"), TEXT("Clear Coat Top Roughness"), TEXT("Bottom Roughness_01"), TEXT("Bottom Roughness_02"), TEXT("Final Flake Brightness") };
const FLinearColor Violet(.068f, .027f, .146f, 0.f);        // of his car in the look of the clock: PalmReferenceSurfaces.inl

void CopyDents(const UMaterialInterface* From, UMaterialInstanceDynamic* To)
{
    if (!From || !To) return;
    for (const TCHAR* const Each : Dents)
        if (FLinearColor Value; From->GetVectorParameterValue(FHashedMaterialParameterInfo(Each), Value)) To->SetVectorParameterValue(Each, Value);
}

/** From one of our paints to another: the soot that is on it, or that has gone again. */
void CopySoot(const UMaterialInterface& From, UMaterialInstanceDynamic& To)
{
    for (const TCHAR* const Each : Colours)
        if (FLinearColor Value; From.GetVectorParameterValue(FHashedMaterialParameterInfo(Each), Value)) To.SetVectorParameterValue(Each, Value);
    for (const TCHAR* const Each : Dials)
        if (float Value; From.GetScalarParameterValue(FHashedMaterialParameterInfo(Each), Value)) To.SetScalarParameterValue(Each, Value);
}

bool IsPaint(const UMaterialInterface* Worn)
{
    const UMaterial* const Master = Worn ? Worn->GetMaterial() : nullptr;
    return Master && Master->GetFName() == TEXT("M_Pack_Carpaint");
}

/** The first paint on a piece of a car, the old one or ours. */
UMaterialInterface* PaintOn(const UStaticMeshComponent& Piece, const UMaterialInterface* Ours)
{
    for (int32 Slot = 0; Slot < Piece.GetNumMaterials(); ++Slot)
        if (UMaterialInterface* const Worn = Piece.GetMaterial(Slot); IsPaint(Worn) || (Worn && Ours && Worn->GetMaterial() == Ours)) return Worn;
    return nullptr;
}

/** Something of ours on a piece of a car, only to be looked at. */
UStaticMeshComponent* Fix(UStaticMeshComponent& Piece, UStaticMesh* Mesh, UMaterialInterface* First, UMaterialInterface* Second, bool bMoves, bool bShadow)
{
    UStaticMeshComponent* const Part = NewObject<UPalmCarPart>(Piece.GetOwner(), NAME_None, RF_Transient);
    Part->SetMobility(EComponentMobility::Movable);
    Part->SetupAttachment(&Piece);
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetGenerateOverlapEvents(false);
    Part->SetCanEverAffectNavigation(false);
    Part->SetStaticMesh(Mesh);
    Part->SetMaterial(0, First);
    Part->SetMaterial(1, Second);
    Part->SetLightingChannels(Piece.LightingChannels.bChannel0, Piece.LightingChannels.bChannel1, Piece.LightingChannels.bChannel2);
    Part->SetEvaluateWorldPositionOffset(bMoves);
    Part->SetVisibleInRayTracing(false);
    Part->SetCastShadow(bShadow);
    Part->bAffectDistanceFieldLighting = false;
    Part->bAffectDynamicIndirectLighting = false;
    Part->RegisterComponent();
    return Part;
}

/** Black from a blast: duller than any paint of ours. Rubber and chrome have gone, too, then. */
bool HasBurnt(const UStaticMeshComponent& Piece)
{
    for (int32 Slot = 0; Slot < Piece.GetNumMaterials(); ++Slot)
        if (const UMaterialInterface* const Worn = Piece.GetMaterial(Slot))
            if (float Rough; Worn->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Clear Coat Top Roughness")), Rough)) return Rough > .5f;
    return false;
}

/** The engine draws nothing at all of a piece until the pipelines of a new material are ready: it keeps the old one until then, and the engine itself makes it anew. True: they are ready now. */
bool PutOn(UStaticMeshComponent& Piece)
{
    Piece.PrecachePSOs();
    if (Piece.IsPSOPrecaching()) return false;
    Piece.MarkRenderStateDirty();
    return true;
}

UTexture2D* Hang(PalmCarShapes::FLevels& Levels, int32 Wide, int32 High, TextureAddress Edge, bool bColour = false)
{
    UTexture2D* const Map = Levels.Num() ? UTexture2D::CreateTransient(Wide, High, PF_B8G8R8A8) : nullptr;
    if (!Map || !Map->GetPlatformData() || Map->GetPlatformData()->Mips.Num() < 1) return nullptr;
    Map->SRGB = bColour;
    Map->NeverStream = true;
    Map->LODGroup = TEXTUREGROUP_World;
    Map->AddressX = Map->AddressY = Edge;
    for (int32 M = 0; M < Levels.Num(); ++M)
    {
        if (M > 0) Map->GetPlatformData()->Mips.Add(new FTexture2DMipMap(FMath::Max(1, Wide >> M), FMath::Max(1, High >> M), 1));
        FTexture2DMipMap& Mip = Map->GetPlatformData()->Mips[M];
        const int64 Size = Levels[M].Num() * int64(sizeof(FColor));
        void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
        if (M > 0) Data = Mip.BulkData.Realloc(Size);
        FMemory::Memcpy(Data, Levels[M].GetData(), Size);
        Mip.BulkData.Unlock();
    }
    Map->UpdateResource();
    Levels.Empty();
    return Map;
}

/** Both levels use exactly the same material slots and panel-local paint coordinates. */
static void FillDetailLevel(UStaticMesh* Mesh, int32 Level, const PalmCarShapes::FPart& Part, const FVector& At,
                            UMaterialInterface* Small, UMaterialInterface* Coat, bool bWorn, FBox& Box)
{
    const int32 Count = Part.Corners.Num();
    FStaticMeshLODResources& Lod = Mesh->GetRenderData()->LODResources[Level];
    FPositionVertexBuffer& Pos = Lod.VertexBuffers.PositionVertexBuffer;
    FStaticMeshVertexBuffer& Tan = Lod.VertexBuffers.StaticMeshVertexBuffer;
    FColorVertexBuffer& Col = Lod.VertexBuffers.ColorVertexBuffer;
    Tan.SetUseFullPrecisionUVs(true); Tan.SetUseHighPrecisionTangentBasis(true);
    Pos.Init(Count); Tan.Init(Count, 1); Col.Init(Count);
    Lod.bHasColorVertexData = true;
    for (int32 I = 0; I < Count; ++I)
    {
        const PalmCarShapes::FPart::FCorner& C = Part.Corners[I];
        const FVector P(-(C.P.X - At.X), -(C.P.Y - At.Y), C.P.Z - At.Z), N(-C.N.X, -C.N.Y, C.N.Z);
        const FVector Along = (FMath::Abs(N.X) < .8 ? FVector::ForwardVector - N * N.X : FVector::RightVector - N * N.Y).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
        Pos.VertexPosition(I) = FVector3f(P);
        Tan.SetVertexTangents(I, FVector3f(Along), FVector3f(FVector::CrossProduct(N, Along)), FVector3f(N));
        Tan.SetVertexUV(I, 0, FVector2f(C.Rough, C.Metal));
        const auto Root = [](float V) { return uint8(FMath::Clamp(FMath::Sqrt(V) * 255.f + .5f, 0.f, 255.f)); };        // the material squares it
        const auto Left = [bWorn](float Gone) { return bWorn ? uint8(255.f - 255.f * FMath::Clamp(Gone, 0.f, 1.f)) : uint8(255); };         // white is whole for the paint of a car that was struck
        Col.VertexColor(I) = C.Ink.A > .5f ? FColor(Root(C.Ink.R), Root(C.Ink.G), Root(C.Ink.B), 255) : FColor(Left(C.Ink.R), Left(C.Ink.G), Left(C.Ink.B), 0);
        Box += P;
    }
    TArray<uint32> Index;
    Index.Reserve(Part.Tris[0].Num() + Part.Tris[1].Num());
    for (int32 S = 0; S < 2; ++S)
    {
        if (Level == 0) Mesh->GetStaticMaterials().Add_GetRef(FStaticMaterial(S == 0 ? Small : Coat, FName(S == 0 ? TEXT("Small") : TEXT("Coat")))).UVChannelData = FMeshUVChannelInfo(100.f);
        if (Part.Tris[S].Num() == 0) continue;
#if WITH_EDITOR
        Mesh->GetSectionInfoMap().Set(Level, Lod.Sections.Num(), FMeshSectionInfo(S));      // InitResources puts these over what is set below
#endif
        FStaticMeshSection& Section = Lod.Sections.AddDefaulted_GetRef();
        Section.MaterialIndex = S;
        Section.FirstIndex = Index.Num(); Section.NumTriangles = Part.Tris[S].Num() / 3;
        Section.MinVertexIndex = 0; Section.MaxVertexIndex = Count - 1;
        Section.bEnableCollision = false; Section.bCastShadow = true;
        Index.Append(Part.Tris[S]);
    }
    Lod.IndexBuffer.SetIndices(Index, EIndexBufferStride::AutoDetect);
}

/** A mesh in the space of the piece of the car it is put on, which looks backwards. bWorn: what has the colour of the car knows how far its paint has gone, and has it in place of an ink. */
UStaticMesh* Mould(UObject* Outer, const PalmCarShapes::FPart& Part, const FVector& At, UMaterialInterface* Small, UMaterialInterface* Coat, bool bWorn = false,
                   const PalmCarShapes::FPart* Street = nullptr)
{
    const int32 Count = Part.Corners.Num();
    if (Count == 0) return nullptr;
    UStaticMesh* const Mesh = NewObject<UStaticMesh>(Outer, NAME_None, RF_Transient);
    Mesh->NeverStream = Mesh->bDoFastBuild = true;
    Mesh->bSupportRayTracing = false;
    Mesh->SetRenderData(MakeUnique<FStaticMeshRenderData>());
    FStaticMeshRenderData& Data = *Mesh->GetRenderData();
    const bool bTwoLevels = Street && !Street->Corners.IsEmpty();
    Data.AllocateLODResources(bTwoLevels ? 2 : 1);
    FBox Box(ForceInit);
    FillDetailLevel(Mesh, 0, Part, At, Small, Coat, bWorn, Box);
    if (bTwoLevels)
    {
        FillDetailLevel(Mesh, 1, *Street, At, Small, Coat, bWorn, Box);
        // Screen size, not physical distance: a narrow cinema lens can
        // still resolve the original rail spacing from across the street.
        Data.ScreenSize[1].Default = .20f;
    }
    Data.Bounds = FBoxSphereBounds(Box);
    Data.ScreenSize[0].Default = 1.f;
    Mesh->InitResources();
    Mesh->CalculateExtendedBounds();
    Mesh->CreateBodySetup();
    return Mesh;
}

/** A part with the folds of the metal under it. Long pieces are cut first, or they would go straight through the folds. */
void Fold(const PalmCarShapes::FPart& From, const PalmDentShape::FBend& Bend, PalmCarShapes::FPart& Into)
{
    PalmDentShape::FSkin Skin;
    Skin.Uvs = 3;
    Skin.Slots = { uint8(PalmDentShape::Black), uint8(PalmDentShape::Black) };
    Skin.Verts.Reserve(From.Corners.Num());
    for (const PalmCarShapes::FPart::FCorner& C : From.Corners)
    {
        PalmDentShape::FVert& V = Skin.Verts.AddDefaulted_GetRef();
        V.P = FVector3f(C.P); V.N = FVector3f(C.N);
        V.Uv[0] = FVector2f(C.Rough, C.Metal); V.Uv[1] = FVector2f(C.Ink.R, C.Ink.G); V.Uv[2] = FVector2f(C.Ink.B, C.Ink.A);
    }
    for (int32 S = 0; S < 2; ++S)
        for (int32 I = 0; I + 2 < From.Tris[S].Num(); I += 3)
        {
            PalmDentShape::FTri& T = Skin.Tris.AddDefaulted_GetRef();
            for (int32 K = 0; K < 3; ++K) T.V[K] = int32(From.Tris[S][I + K]);
            T.Slot = S;
        }
    PalmDentShape::Cut(Skin, Bend);
    // What a corner looks at turns as the faces round it do.
    const int32 Count = Skin.Verts.Num();
    TArray<FVector3f> Was, Is;
    const auto Faces = [&Skin, Count](TArray<FVector3f>& Sums)
    {
        Sums.SetNumZeroed(Count);
        for (const PalmDentShape::FTri& T : Skin.Tris)
        {
            const FVector3f &A = Skin.Verts[T.V[0]].P, Face = FVector3f::CrossProduct(Skin.Verts[T.V[2]].P - A, Skin.Verts[T.V[1]].P - A);
            for (const int32 V : T.V) Sums[V] += Face;
        }
    };
    Faces(Was);
    for (PalmDentShape::FVert& V : Skin.Verts)
    {
        if (V.Uv[2].Y < .5f)
        {
            const FVector3f Gone = Bend.Worn(V.P, V.N);
            V.Uv[1] = FVector2f(Gone.X, Gone.Y); V.Uv[2].X = Gone.Z;
        }
        V.P = Bend.Of(V.P, UPalmDents::PartAt(Bend.Frame, V.P));
    }
    Faces(Is);
    Into.Corners.Reserve(Count);
    for (int32 I = 0; I < Count; ++I)
    {
        const PalmDentShape::FVert& V = Skin.Verts[I];
        const FVector N(V.N), Now = Was[I].SizeSquared() > 1.e-8f && Is[I].SizeSquared() > 1.e-8f ? FQuat::FindBetweenVectors(FVector(Was[I]), FVector(Is[I])).RotateVector(N) : N;
        Into.Corners.Add({ FVector(V.P), Now.GetSafeNormal(UE_SMALL_NUMBER, N), FLinearColor(V.Uv[1].X, V.Uv[1].Y, V.Uv[2].X, V.Uv[2].Y), V.Uv[0].X, V.Uv[0].Y });
    }
    for (const PalmDentShape::FTri& T : Skin.Tris) for (const int32 V : T.V) Into.Tris[T.Slot].Add(uint32(V));
}
}

#include "PalmCoachwork.inl"
#include "PalmRiftCast.inl"

void UPalmCarBody::Begin()
{
    using namespace PalmCarSkin;
    bBegun = true;
    Maps.SetNum(Kinds);
    Shapes.SetNum(PalmCarSkin::ShapeCount * 3);
    KitShapes.SetNum(KitCount);
    PlateShapes.SetNum(Kinds * 2);
    Pictures.SetNum(PalmCarShapes::NumberCount);
    Paint = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmDetail/M_PalmCarPaint.M_PalmCarPaint"), nullptr, LOAD_NoWarn | LOAD_Quiet);
    Trim = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmDetail/M_PalmCarTrim.M_PalmCarTrim"), nullptr, LOAD_NoWarn | LOAD_Quiet);
    UE_LOG(LogTemp, Display, TEXT("PALM_CARBODY start coat=%d parts=%d shape=%d paint=%s trim=%s"), GCoat, GBody, GShape, Paint ? TEXT("new") : TEXT("old"), Trim ? TEXT("new") : TEXT("none"));
    Ready = MakeShared<FReady>();
    Ready->Studio = MakeShared<PalmCoachwork::FShop>();
    TArray<PalmCarShapes::FBody> Bodies;
    for (int32 K = 0; K < Kinds; ++K)
        if (const FPalmPackRow* const Row = PalmVehicleCabin::FindPackRow(Models[K])) Bodies.Add({ K, Row->WheelFR, Row->WheelRR, Row->RightHinge });
    Work = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Into = Ready, Bodies = MoveTemp(Bodies)]
    {
        const double From = FPlatformTime::Seconds();
        Into->Studio->Read();
        PalmGrid86::Print(Into->Prints);
        PalmCarShapes::DrawNoise(Into->Noise);
        for (const PalmCarShapes::FBody& Body : Bodies)
        {
            PalmCarShapes::DrawSeams(Body.Car, Into->Seams[Body.Car]);
            for (int32 Side = 0; Side < 3; ++Side) PalmCarShapes::Fill(Body, Side == 0 ? 0 : Side == 1 ? -1 : 1, Into->Parts[Body.Car][Side]);
            const int32 Club = PalmCarSkin::TrimIndex(Body.Car, PalmCarShapes::FirstClub);
            if (Club != Body.Car)
                for (int32 Side = 0; Side < 3; ++Side) PalmCarShapes::Fill(Body, Side == 0 ? 0 : Side == 1 ? -1 : 1, Into->Parts[Club][Side], false);
            for (int32 K = 0; K < PalmCarSkin::KitCount; ++K) if (PalmCarSkin::Kits[K].Kind == Body.Car) PalmCarShapes::FillKit(Body, PalmCarSkin::Kits[K].What, Into->Kits[K]);
        }
        Into->Ms = (FPlatformTime::Seconds() - From) * 1000.;
    }, UE::Tasks::ETaskPriority::Normal);       // a few milliseconds that the cars wait for: among the tasks of the background it was over half a second
    Stamping = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Into = Ready]      // nobody waits for these
    {
        for (int32 I = 0; I < Kinds * 2; ++I) PalmCarShapes::FillPlate(I / 2, I % 2 != 0, Into->Holders[I / 2][I % 2]);
        for (int32 I = 0; I < PalmCarShapes::NumberCount; ++I) PalmCarShapes::DrawPlate(PalmCarShapes::Numbers[I], Into->Plates[I]);
    }, UE::Tasks::ETaskPriority::BackgroundLow);
}

UTexture2D* UPalmCarBody::Seams(int32 Kind)
{
    if (!Maps[Kind] && Ready) Maps[Kind] = PalmCarSkin::Hang(Ready->Seams[Kind], PalmCarShapes::SeamsWide, PalmCarShapes::SeamsHigh, TA_Clamp);
    return Maps[Kind];
}

UStaticMesh* UPalmCarBody::Shape(int32 Kind, int32 Side)
{
    TObjectPtr<UStaticMesh>& Mesh = Shapes[Kind * 3 + Side];
    if (Mesh || !Ready) return Mesh;
    const int32 Base = Kind < Kinds ? Kind : PalmCarSkin::Smooth[Kind - Kinds];
    const FPalmPackRow* const Row = PalmVehicleCabin::FindPackRow(PalmCarSkin::Models[Base]);
    const FVector At = !Row || Side == 0 ? FVector::ZeroVector : Side == 1 ? Row->LeftHinge : Row->RightHinge;
    Mesh = PalmCarSkin::Mould(this, Ready->Parts[Kind][Side], At, Trim, Paint);
    return Mesh;
}

UStaticMesh* UPalmCarBody::KitShape(int32 Kit)
{
    TObjectPtr<UStaticMesh>& Mesh = KitShapes[Kit];
    if (!Mesh && Ready) Mesh = PalmCarSkin::Mould(this, Ready->Kits[Kit], FVector::ZeroVector, Trim, Paint);
    return Mesh;
}

UStaticMesh* UPalmCarBody::PlateShape(int32 Kind, bool bAhead)
{
    TObjectPtr<UStaticMesh>& Mesh = PlateShapes[Kind * 2 + bAhead];
    if (!Mesh && Ready) Mesh = PalmCarSkin::Mould(this, Ready->Holders[Kind][bAhead], FVector::ZeroVector, Paint, Paint);
    return Mesh;
}

UTexture2D* UPalmCarBody::Picture(int32 Number)
{
    if (!Pictures[Number] && Ready) Pictures[Number] = PalmCarSkin::Hang(Ready->Plates[Number], PalmCarShapes::PlateWide, PalmCarShapes::PlateHigh, TA_Clamp, true);
    return Pictures[Number];
}

// Everything on wheels that is made of a body and two doors. How it has been kept goes by its kind and its number: the same in every session.
void UPalmCarBody::Meet(APalmVehicle& Car)
{
    const FPalmCarPaint::FSkin Skin = FPalmCarPaint::SkinOf(Car);
    if (!Skin.Row || !Skin.Pieces[0]) { Ready->Studio->Meet(Car); return; }
    const int32 Kind = [&Skin] { for (int32 K = 0; K < Kinds; ++K) if (FCString::Strcmp(Skin.Row->Body, PalmCarSkin::BodyKeys[K]) == 0) return K; return int32(INDEX_NONE); }();
    if (Kind == INDEX_NONE) return;
    FOne& One = Cars.AddDefaulted_GetRef();
    One.Car = &Car;
    One.Kind = Kind;
    One.Seed = float(FMath::Frac(.17 + Cars.Num() * .6180339887));
    const float Luck = float(FMath::Frac(.41 + Cars.Num() * .7548776662));
    const FName Model(Skin.Row->Id);
    One.bOwn = Model == TEXT("Ronin");
    One.Number = One.bOwn ? 0 : Model.ToString().StartsWith(TEXT("Police")) ? 1 + Cars.Num() % 2 : Model == TEXT("PalmCab") ? 3 + Cars.Num() % 2
        : PalmCarShapes::NumbersOfOthers + Cars.Num() * 3 % (PalmCarShapes::NumberCount - PalmCarShapes::NumbersOfOthers);
    if (!Skin.bLoaded)
        for (int32 K = 0; K < PalmCarSkin::KitCount; ++K)
            if (Model == PalmCarSkin::Kits[K].Model && FMath::Frac(.17 + Cars.Num() * .5698402910) < PalmCarSkin::Kits[K].Share) One.Kit = K;
    const int32 Edition = PalmGrid86::Index(Car, Skin.Row->Id);
    if (Edition != INDEX_NONE)
    {
        One.Number = PalmCarShapes::FirstClub + Edition;
        for (int32 K = 0; K < PalmCarSkin::KitCount; ++K)
            if (Model == PalmCarSkin::Kits[K].Model) One.Kit = K;
        if (!Ready->Vinyl[Edition].Get() && !Ready->Prints[Edition].Mips.IsEmpty())
        {
            Ready->Vinyl[Edition].Reset(PalmPicture::Make(Ready->Prints[Edition]));
            Ready->Prints[Edition] = PalmPicture::FSizes();
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_GRID86 model=%s vinyl=%d kit=%d"), Skin.Row->Id, Ready->Vinyl[Edition].Get() != nullptr, One.Kit);
        One.Dust = .08f;
        One.Gloss = .053f;
        return;
    }
    // The mirrored street is a blur from a roughness of .12 on, so that even an old car still shows a horizon; below .05 nothing smooths it any more, and the edge of a sign falls into steps. See palm.CarCoat.Night, too.
    if (Skin.Age == FPalmCarPaint::EAge::New) { One.Dust = .06f + .10f * Luck; One.Gloss = .05f; }
    else if (Skin.Age == FPalmCarPaint::EAge::Old) { One.Dust = .48f + .32f * Luck; One.Sun = .35f + .40f * One.Seed; One.Gloss = .085f + .03f * Luck; }
    else if (One.bOwn) { One.Dust = .10f; One.Gloss = .05f; }
    else if (Model == TEXT("PoliceCruiser") || Model == TEXT("PoliceSUV")) { One.Dust = .16f; One.Gloss = .055f; }
    else if (Model == TEXT("PalmCab")) { One.Dust = .42f; One.Gloss = .07f; }
    else if (Kind == PalmCarShapes::Pickup) { One.Dust = .62f; One.Sun = .2f; One.Gloss = .065f; }
    else { One.Dust = (Kind == PalmCarShapes::Muscle ? .16f : .30f) + .14f * Luck; One.Gloss = .055f + .015f * Luck; }
}

// The new paint over the old one, which is kept for the switch. Where the game was packed without the new one, the old one gets at least its shine.
void UPalmCarBody::Wear(FOne& One, float Wet)
{
    using namespace PalmCarSkin;
    One.bCoated = true;
    APalmVehicle* const Car = One.Car.Get();
    UTexture2D* const Map = Paint ? Seams(One.Kind) : nullptr;
    if (!Car || (Paint && !Map)) return;
    Undress(One, true);       // they wear the old one
    const FPalmCarPaint::FSkin Skin = FPalmCarPaint::SkinOf(*Car);
    if (!Skin.Pieces[0]) return;        // it has been made into something else since
    UPalmCrashFx* const Fx = UPalmCrashFx::In(Car);
    One.bTinted = false;
    One.bTorn = UPalmCarWreck::Reshaped(*Car);
    One.bSooty = One.bBurnt = HasBurnt(*Skin.Pieces[0]);
    One.Hurt = Skin.Hurt;
    One.Wet = Wet;
    One.Dull = Dull;
    One.Sky = Sky;
    const float Luck = float(FMath::Frac(One.Seed * 12.55));
    const int32 Edition = PalmGrid86::Index(*Car, Skin.Row->Id);
    UTexture2D* const Vinyl = Edition != INDEX_NONE && !One.bBurnt ? Ready->Vinyl[Edition].Get() : nullptr;
    const FBand* const Band = One.bOwn || Vinyl ? nullptr : Algo::FindByPredicate(Bands, [&Skin, Luck](const FBand& Each) { return Luck < Each.Share && FCString::Strcmp(Each.Model, Skin.Row->Id) == 0; });
    FLinearColor Body(ForceInit);
    for (int32 Side = 0; Side < 3; ++Side)
    {
        UStaticMeshComponent* const Piece = Skin.Pieces[Side];
        if (!Piece) continue;
        UMaterialInterface* From = nullptr;
        UMaterialInstanceDynamic* Mine = nullptr;
        float Soot = 0.f, Shiny = 0.f;
        FLinearColor Clean(ForceInit);          // what is under the soot
        for (int32 Slot = 0; Slot < Piece->GetNumMaterials(); ++Slot)
        {
            UMaterialInterface* const Worn = Piece->GetMaterial(Slot);
            if (!IsPaint(Worn)) continue;
            if (Worn != From)
            {
                From = Worn;
                UMaterialInstanceDynamic* const Own = Cast<UMaterialInstanceDynamic>(Worn);
                Mine = UMaterialInstanceDynamic::Create(Paint ? Paint.Get() : Own ? Own->Parent.Get() : Worn, Piece);
                if (!Mine) continue;
                if (!Paint && Own) Mine->CopyParameterOverrides(Own);
                Soot = Fx ? Fx->Soot(Own, Clean, Shiny) : 0.f;
                if (FLinearColor Tint; Worn->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Car Paint Color")), Tint))
                {
                    if (Soot > 0.f) Tint = Clean;
                    if (Vinyl) Tint = PalmGrid86::Series[Edition].Enamel;
                    Mine->SetVectorParameterValue(TEXT("Car Paint Color"), Tint);
                    if (Side == 0) Body = Tint;
                    if (Band && Tint.Equals(Body, .01f))        // a door from another car has none
                    {
                        Mine->SetVectorParameterValue(TEXT("Band"), FLinearColor(Band->Kind, Band->From, Band->To, Band->Climb));
                        Mine->SetVectorParameterValue(TEXT("Band Color"), InkOver(Tint, Band->Ink, float(FMath::Frac(One.Seed * 3.7))));
                    }
                }
                if (float Metal; Worn->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Car Paint Metallic")), Metal))
                {
                    if (Soot > 0.f) Metal = Shiny;
                    // From the factory every one has the same flakes in its paint. The light colours of the time were plain enamels; silver has them, and whatever is dark.
                    FLinearColor Tint(ForceInit);
                    Mine->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Car Paint Color")), Tint);
                    const float High = FMath::Max3(Tint.R, Tint.G, Tint.B), Low = FMath::Min3(Tint.R, Tint.G, Tint.B);
                    if (Paint && Skin.Age == FPalmCarPaint::EAge::Factory && !One.bOwn && High > .3f && (High > .6f || Low < .8f * High)) Metal = FMath::Min(Metal, .08f);
                    Mine->SetScalarParameterValue(TEXT("Car Paint Metallic"), Metal);
                }
                if (Vinyl)
                {
                    Mine->SetTextureParameterValue(TEXT("Decal"), Vinyl);
                    Mine->SetScalarParameterValue(TEXT("Show Decal"), 1.f);
                    Mine->SetScalarParameterValue(TEXT("Car Paint Metallic"), .12f);
                }
                else if (float Shown; Worn->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Show Decal")), Shown) && Shown > .5f)
                {
                    UTexture* Sign = nullptr;
                    if (Worn->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("Decal")), Sign) && Sign) { Mine->SetTextureParameterValue(TEXT("Decal"), Sign); Mine->SetScalarParameterValue(TEXT("Show Decal"), 1.f); }
                }
                if (float Flakes; Worn->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Final Flake Brightness")), Flakes) && Flakes < .01f) Mine->SetScalarParameterValue(TEXT("Final Flake Brightness"), 0.f);
                float Rough = 0.f;
                Worn->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Clear Coat Top Roughness")), Rough);
                Mine->SetScalarParameterValue(TEXT("Clear Coat Top Roughness"), One.bBurnt && Soot <= 0.f ? Rough : One.Gloss + Dull);
                Mine->SetScalarParameterValue(TEXT("Seam Dark"), One.bTorn ? 0.f : 1.f);
                Mine->SetScalarParameterValue(TEXT("Orange Peel Strength"), .4f);      // more of it breaks up what the picture mirrors with a quarter of its dots
                CopyDents(Own, Mine);
                const FVector At = Side == 0 ? FVector::ZeroVector : Side == 1 ? Skin.Row->LeftHinge : Skin.Row->RightHinge;
                Mine->SetVectorParameterValue(TEXT("Piece"), FLinearColor(At.X, At.Y, At.Z, One.Seed));
                Mine->SetVectorParameterValue(TEXT("Shape"), FLinearColor(Skin.Row->Dimensions.Y * .43, Skin.Row->WheelFR.X, Skin.Row->WheelRR.X, 0.));
                Mine->SetVectorParameterValue(TEXT("Wear"), FLinearColor(One.Dust, One.Sun, Wet, Sky));
                if (Map) { Mine->SetTextureParameterValue(TEXT("Noise"), Noise); Mine->SetTextureParameterValue(TEXT("Seams"), Map); }
            }
            if (!Mine) continue;
            FCoat& Coat = One.Coats.AddDefaulted_GetRef();
            Coat.Piece = Piece; Coat.Slot = Slot; Coat.Mine = Mine;
            Coat.Before.Reset(Worn);
            if (Piece->OverrideMaterials.Num() <= Slot) Piece->OverrideMaterials.SetNumZeroed(Slot + 1);
            Piece->OverrideMaterials[Slot] = Mine;
        }
        if (Soot > 0.f) { Fx->Char(*Car, *Piece, Soot); One.bSooty = true; }
        if (Mine && !PutOn(*Piece)) ++Waiting;
    }
    if (UPalmDents::Shaped(*Car)) UPalmCarWreck::Redraw(*Car);           // where the paint is gone it says with the vertices
    if (!One.bTorn) return;
    // A wreck shows pieces of its body on their own.
    TInlineComponentArray<UStaticMeshComponent*> All(Car);
    for (UStaticMeshComponent* const Each : All)
        for (int32 Slot = 0; Slot < Each->GetNumMaterials(); ++Slot)
            if (const FCoat* const Coat = One.Coats.FindByPredicate([Worn = Each->GetMaterial(Slot)](const FCoat& Old) { return Worn && Old.Before.Get() == Worn; })) Each->SetMaterial(Slot, Coat->Mine.Get());
}

void UPalmCarBody::Strip(FOne& One)
{
    using namespace PalmCarSkin;
    APalmVehicle* const Car = One.Car.Get();
    UPalmCrashFx* const Fx = UPalmCrashFx::In(Car);
    for (FCoat& Coat : One.Coats)
    {
        UStaticMeshComponent* const Piece = Coat.Piece.Get();
        UMaterialInstanceDynamic* const Mine = Coat.Mine.Get();
        UMaterialInterface* Before = Coat.Before.Get();
        if (!Car || !Piece || !Mine || !Before || Piece->GetMaterial(Coat.Slot) != Mine) continue;
        if ((One.Hurt > 0.f || One.bTinted) && !Before->IsA<UMaterialInstanceDynamic>()) Before = UMaterialInstanceDynamic::Create(Before, Piece);
        UMaterialInstanceDynamic* const Own = Cast<UMaterialInstanceDynamic>(Before);
        CopyDents(Mine, Own);
        if (Own && One.bTinted) Own->SetVectorParameterValue(TEXT("Car Paint Color"), Violet);      // the look of the clock sees to his car again only when it gets or loses a piece
        // A wreck shows pieces of its body on their own.
        TInlineComponentArray<UStaticMeshComponent*> All(Car);
        for (UStaticMeshComponent* const Each : All)
            for (int32 Slot = 0; Slot < Each->GetNumMaterials(); ++Slot) if (Each->GetMaterial(Slot) == Mine) Each->SetMaterial(Slot, Before);
        FLinearColor Clean(ForceInit);
        float Shiny = 0.f;
        if (const float Soot = Fx ? Fx->Soot(Mine, Clean, Shiny) : 0.f; Soot > 0.f) Fx->Char(*Car, *Piece, Soot);
    }
    One.Coats.Reset();
    One.bCoated = false;
}

// One of our meshes on a piece of a car, with materials that know its dents, its dust and the rain. The picture on a cab or a police car lies on the body by coordinates that our
// meshes do not have, and the seams of the body do not go on over a wing: both get a copy of its paint without.
bool UPalmCarBody::Bolt(FOne& One, int32 Which)
{
    using namespace PalmCarSkin;
    APalmVehicle* const Car = One.Car.Get();
    if (!Car) return false;
    const FPalmCarPaint::FSkin Skin = FPalmCarPaint::SkinOf(*Car);
    const bool bKit = Which == 3;
    UStaticMeshComponent* const Piece = Skin.Pieces[Which % 3];
    UStaticMesh* const Mesh = !Piece ? nullptr : bKit ? KitShape(One.Kit) : Shape(PalmCarSkin::TrimIndex(One.Kind, One.Number), Which);
    UMaterialInterface* Coat = Mesh ? PaintOn(*Piece, Paint) : nullptr;
    UMaterialInstanceDynamic* const Small = Coat ? UMaterialInstanceDynamic::Create(Trim, Piece) : nullptr;
    if (!Small) return false;
    Small->SetVectorParameterValue(TEXT("Piece"), FLinearColor(0.f, 0.f, Which % 3 == 0 ? 0.f : float(Skin.Row->LeftHinge.Z), 0.f));
    Small->SetVectorParameterValue(TEXT("Wear"), FLinearColor(One.Dust, One.Sun, FMath::Max(One.Wet, 0.f), 0.f));
    CopyDents(Coat, Small);
    UPalmDents::Trim(*One.Car, Which % 3, Small);
    float Shown = 0.f;
    Coat->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Show Decal")), Shown);
    if (bKit || (Which == 0 && Shown > .5f))
    {
        UMaterialInstanceDynamic* const Was = Cast<UMaterialInstanceDynamic>(Coat);
        if (UMaterialInstanceDynamic* const Plain = UMaterialInstanceDynamic::Create(Was ? Was->Parent.Get() : Coat, Piece))
        {
            if (Was) Plain->CopyParameterOverrides(Was);
            Plain->SetScalarParameterValue(TEXT("Show Decal"), 0.f);
            if (bKit) Plain->SetScalarParameterValue(TEXT("Seam Dark"), 0.f);
            One.Plain[Which / 3] = Plain;
            Coat = Plain;
        }
    }
    One.Parts[Which] = Fix(*Piece, Mesh, Small, Coat, Skin.bDented, bKit ? One.bKitShades : One.bShades);
    One.Small[Which] = Small;
    if (Which == 0 && Said < 12) { ++Said; UE_LOG(LogTemp, Display, TEXT("PALM_CARBODY parts car=%s body=%s triangles=%d"), Skin.Row->Id, Skin.Row->Body, Mesh->GetRenderData()->LODResources[0].GetNumTriangles()); }
    return true;
}

void UPalmCarBody::Follow(FOne& One, bool bDented)
{
    const APalmVehicle& Car = *One.Car.Get();
    const uint32 Shape = UPalmDents::ShapeOf(Car);
    int32 Which = 0;
    while (Which < 4 && (!One.Parts[Which].IsValid() || One.Shapes[Which] == Shape)) ++Which;
    if (Which == 4)
    {
        if (Shape == 0) One.Bent.Reset();
        return;
    }
    UStaticMesh* Mesh = nullptr;
    if (Shape == 0) Mesh = Which == 3 ? KitShape(One.Kit) : this->Shape(PalmCarSkin::TrimIndex(One.Kind, One.Number), Which);
    else if (!One.Bent || One.Bent->Shape != Shape)
    {
        if (One.Bent && !One.Bent->Work.IsCompleted()) return;
        const TSharedPtr<FPalmCarBent> New = MakeShared<FPalmCarBent>();
        New->Shape = Shape;
        New->Work = UE::Tasks::Launch(UE_SOURCE_LOCATION, [New, Bend = UPalmDents::BendOf(Car), From = Ready, Kind = PalmCarSkin::TrimIndex(One.Kind, One.Number), Kit = One.Kit]
        {
            for (int32 I = 0; Bend && I < 4; ++I) if (I < 3 || Kit != INDEX_NONE) PalmCarSkin::Fold(I < 3 ? From->Parts[Kind][I] : From->Kits[Kit], *Bend, New->Parts[I]);
        });
        One.Bent = New;
        return;
    }
    else if (!One.Bent->Work.IsCompleted()) return;
    else
    {
        const FPalmPackRow* const Row = Which == 1 || Which == 2 ? PalmVehicleCabin::FindPackRow(PalmCarSkin::Models[One.Kind]) : nullptr;
        Mesh = PalmCarSkin::Mould(One.Parts[Which].Get(), One.Bent->Parts[Which], !Row ? FVector::ZeroVector : Which == 1 ? Row->LeftHinge : Row->RightHinge, Trim, Paint, true);
        if (Said < 24) { ++Said; UE_LOG(LogTemp, Display, TEXT("PALM_CARBODY bent car=%s part=%d corners=%d shape=%u"), *Car.GetName(), Which, One.Bent->Parts[Which].Corners.Num(), Shape); }
    }
    One.Shapes[Which] = Shape;
    UStaticMeshComponent* const Part = One.Parts[Which].Get();
    if (Mesh) Part->SetStaticMesh(Mesh);
    Part->SetEvaluateWorldPositionOffset(bDented && Shape == 0);
    Part->SetVisibility(true);
    // The mesh has the dents now, and the materials of these parts none.
    for (UMaterialInstanceDynamic* const Skin : { One.Small[Which].Get(), Which % 3 == 0 ? One.Plain[Which / 3].Get() : nullptr })
    {
        if (!Skin) continue;
        for (const TCHAR* const Push : { TEXT("CrashD0"), TEXT("CrashD1"), TEXT("CrashD2"), TEXT("CrashD3") }) Skin->SetVectorParameterValue(Push, FLinearColor(0.f, 0.f, 0.f, 0.f));
        if (Skin != One.Small[Which].Get()) Skin->SetScalarParameterValue(TEXT("Struck"), Shape != 0 ? 1.f : 0.f);
    }
    if (Shape == 0) One.Hurt = -1.f;            // looked at anew, with the dents that the material knows
}

void UPalmCarBody::Unbolt(FOne& One, int32 Which)
{
    One.Shapes[Which] = 0;
    if (UStaticMeshComponent* const Part = One.Parts[Which].Get()) Part->DestroyComponent();
    One.Parts[Which] = nullptr; One.Small[Which] = nullptr;
    if (Which % 3 == 0) One.Plain[Which / 3] = nullptr;
}

// Its number, over the blank plates of the model: lacquer over paint, like the body, but without its seams.
bool UPalmCarBody::Screw(FOne& One)
{
    using namespace PalmCarSkin;
    APalmVehicle* const Car = One.Car.Get();
    const FPalmCarPaint::FSkin Skin = Car && Paint ? FPalmCarPaint::SkinOf(*Car) : FPalmCarPaint::FSkin();
    UTexture2D* const Map = Skin.Pieces[0] ? Picture(One.Number) : nullptr;
    UMaterialInstanceDynamic* const Sign = Map ? UMaterialInstanceDynamic::Create(Paint, Skin.Pieces[0]) : nullptr;
    if (!Sign) return false;
    Sign->SetTextureParameterValue(TEXT("Decal"), Map);
    Sign->SetTextureParameterValue(TEXT("Noise"), Noise);
    Sign->SetVectorParameterValue(TEXT("Piece"), FLinearColor(0.f, 0.f, 0.f, One.Seed));
    Sign->SetVectorParameterValue(TEXT("Shape"), FLinearColor(Skin.Row->Dimensions.Y * .43, Skin.Row->WheelFR.X, Skin.Row->WheelRR.X, 0.));
    Sign->SetVectorParameterValue(TEXT("Wear"), FLinearColor(One.Dust, 0.f, FMath::Max(One.Wet, 0.f), 0.f));
    for (const TPair<const TCHAR*, float>& Each : { TPair<const TCHAR*, float>(TEXT("Show Decal"), 1.f), TPair<const TCHAR*, float>(TEXT("Seam Dark"), 0.f), TPair<const TCHAR*, float>(TEXT("Car Paint Metallic"), 0.f),
        TPair<const TCHAR*, float>(TEXT("Final Flake Brightness"), 0.f), TPair<const TCHAR*, float>(TEXT("Clear Coat Top Roughness"), .26f) }) Sign->SetScalarParameterValue(Each.Key, Each.Value);
    CopyDents(PaintOn(*Skin.Pieces[0], Paint), Sign);
    UPalmDents::Trim(*One.Car, 0, Sign);
    for (int32 I = 0; I < (Skin.bPlateAhead ? 2 : 1); ++I)
        if (UStaticMesh* const Mesh = PlateShape(One.Kind, I != 0)) One.Plates[I] = Fix(*Skin.Pieces[0], Mesh, Sign, Sign, Skin.bDented, false);
    One.Sign = Sign;
    for (const auto& Plate : One.Plates) if (Plate.IsValid()) Plate->ComponentTags.Add(UPalmDents::Stiff);
    UPalmDents::Settle(*Car);
    if (Signed++ == 0) UE_LOG(LogTemp, Display, TEXT("PALM_CARBODY plates first car=%s number=%s of=%d"), Skin.Row->Id, PalmCarShapes::Numbers[One.Number].Text, PalmCarShapes::NumberCount);
    return One.Plates[0].IsValid();
}

void UPalmCarBody::Unscrew(FOne& One)
{
    for (TWeakObjectPtr<UStaticMeshComponent>& Each : One.Plates) { if (Each.IsValid()) Each->DestroyComponent(); Each = nullptr; }
    One.Sign = nullptr;
}

void UPalmCarBody::Undress(FOne& One, bool bAll)
{
    for (int32 Which = 0; Which < (bAll ? 4 : 3); ++Which) Unbolt(One, Which);
    if (bAll) Unscrew(One);
    One.Dressed = 0;
}

// The rain, new dents, and whether its metal has been bent for real: then nothing lies any more where the picture of the seams has it.
void UPalmCarBody::Look(FOne& One, float Wet)
{
    using namespace PalmCarSkin;
    APalmVehicle* const Car = One.Car.Get();
    if (!Car) return;
    const FPalmCarPaint::FSkin Skin = FPalmCarPaint::SkinOf(*Car);
    if (!Skin.Pieces[0]) return;
    const bool bTorn = UPalmCarWreck::Reshaped(*Car);
    if (bTorn && (One.Dressed || One.Parts[3].IsValid() || One.Sign.IsValid())) Undress(One, true);
    if (bTorn != One.bTorn)
    {
        One.bTorn = bTorn;
        for (const FCoat& Coat : One.Coats) if (UMaterialInstanceDynamic* const Mine = Coat.Mine.Get()) Mine->SetScalarParameterValue(TEXT("Seam Dark"), bTorn ? 0.f : 1.f);
    }
    if (FMath::Abs(Wet - One.Wet) > .045f || (Wet == 0.f && One.Wet != 0.f) || One.Sky != Sky)
    {
        One.Wet = Wet;
        One.Sky = Sky;
        const FLinearColor Wear(One.Dust, One.Sun, Wet, Sky);
        for (const FCoat& Coat : One.Coats) if (UMaterialInstanceDynamic* const Mine = Coat.Mine.Get()) Mine->SetVectorParameterValue(TEXT("Wear"), Wear);
        for (const auto& Small : One.Small) if (Small.IsValid()) Small->SetVectorParameterValue(TEXT("Wear"), Wear);
        for (const auto& Plain : One.Plain) if (Plain.IsValid()) Plain->SetVectorParameterValue(TEXT("Wear"), Wear);
        if (One.Sign.IsValid()) One.Sign->SetVectorParameterValue(TEXT("Wear"), FLinearColor(One.Dust, 0.f, Wet, 0.f));
    }
    if (One.Dull != Dull && One.bCoated && !One.bSooty && Skin.Hurt == One.Hurt)      // with a new wound it may have got its soot a moment ago, and has to stay dull
    {
        One.Dull = Dull;
        for (const FCoat& Coat : One.Coats) if (UMaterialInstanceDynamic* const Mine = Coat.Mine.Get()) Mine->SetScalarParameterValue(TEXT("Clear Coat Top Roughness"), One.Gloss + Dull);
        for (const auto& Plain : One.Plain) if (Plain.IsValid()) Plain->SetScalarParameterValue(TEXT("Clear Coat Top Roughness"), One.Gloss + Dull);
    }
    if (Skin.Hurt != One.Hurt)
    {
        const UPalmCrashFx* const Fx = UPalmCrashFx::In(Car);
        const UMaterialInterface* const Skinned = PaintOn(*Skin.Pieces[0], Paint);
        FLinearColor Clean(ForceInit);
        float Shiny = 0.f;
        One.Hurt = Skin.Hurt;
        One.bBurnt = HasBurnt(*Skin.Pieces[0]);
        One.bSooty = One.bBurnt || (Fx && Fx->Soot(Skinned, Clean, Shiny) > 0.f);
        if (One.bBurnt) Undress(One, true);
        CopyDents(Skinned, One.Sign.Get());
        UPalmDents::Trim(*Car, 0, One.Sign.Get());
        for (const auto& Plate : One.Plates) if (Plate.IsValid()) Plate->SetEvaluateWorldPositionOffset(Skin.bDented && !UPalmDents::Shaped(*Car));
        for (int32 Which = 0; Which < 4; ++Which)
        {
            UStaticMeshComponent* const Part = One.Parts[Which].Get();
            const UStaticMeshComponent* const Piece = Skin.Pieces[Which % 3];
            if (!Part || !Piece) continue;
            for (int32 Slot = 0; Slot < Piece->GetNumMaterials(); ++Slot)
            {
                UMaterialInstanceDynamic* const Worn = Cast<UMaterialInstanceDynamic>(Piece->GetMaterial(Slot));
                if (!Worn || !(IsPaint(Worn) || (Paint && Worn->GetMaterial() == Paint))) continue;
                CopyDents(Worn, One.Small[Which].Get());
                const bool bBent = One.Shapes[Which] != 0;
                if (!bBent) UPalmDents::Trim(*Car, Which % 3, One.Small[Which].Get());
                UMaterialInstanceDynamic* const Plain = Which % 3 == 0 ? One.Plain[Which / 3].Get() : nullptr;
                if (Plain) { CopyDents(Worn, Plain); CopySoot(*Worn, *Plain); if (!bBent) UPalmDents::Trim(*Car, 0, Plain); }
                else Part->SetMaterial(1, Worn);        // it may have got one of its own with this dent
                break;
            }
            Part->SetEvaluateWorldPositionOffset(Skin.bDented && One.Shapes[Which] == 0);
            if (Which % 3 != 0) Part->SetVisibility(One.Shapes[Which] != 0 || UPalmDents::Sunk(*Car, Which == 1 ? 2 : 3) < 4.f);          // where no metal can be bent, the strip of a door that is pushed in has come off
        }
    }
    Follow(One, Skin.bDented);
    // The look of the clock has a violet of its own for his car, and it knows it by the paint that is under this one.
    if (One.bOwn && One.bCoated && !One.bTinted && !One.bSooty && (FPalmBeachLook::IsReferenceDay(GetWorld()) || FPalmBeachLook::IsReferenceNight(GetWorld())))
    {
        One.bTinted = true;
        for (const FCoat& Coat : One.Coats) if (UMaterialInstanceDynamic* const Mine = Coat.Mine.Get()) Mine->SetVectorParameterValue(TEXT("Car Paint Color"), Violet);
        for (const auto& Plain : One.Plain) if (Plain.IsValid()) Plain->SetVectorParameterValue(TEXT("Car Paint Color"), Violet);
    }
}

// The cars that fill the picture most get the small parts, and more of them their kits; whoever goes away gives them back later than he came by them.
void UPalmCarBody::Choose()
{
    using namespace PalmCarSkin;
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const APlayerCameraManager* const Camera = PC ? PC->PlayerCameraManager.Get() : nullptr;
    if (!Camera) return;
    const double Lens = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Camera->GetFOVAngle(), 5.f, 120.f) * .5));
    TArray<TPair<double, int32>, TInlineAllocator<32>> Close;
    for (int32 I = 0; I < Cars.Num(); ++I)
    {
        FOne& One = Cars[I];
        One.bKit = One.bPlate = false;
        const APalmVehicle* const Car = One.Car.Get();
        if (!Car || Car->IsHidden() || One.bTorn || One.bBurnt) continue;
        const double Away = FVector::Dist(Eye, Car->GetActorLocation()) * Lens;
        if (Away < KitUntil) Close.Add({ One.Dressed ? Away * .8 : Away, I });
    }
    Close.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
    const float Late = PalmCity::Now(GetWorld()).Late;
    if (Most == 0 || Late < .05f) Most = MostDressed; else if (Late > .2f) Most = FewDressed;
    Near.Reset();
    int32 Fitted = 0, Numbered = 0;
    for (const TPair<double, int32>& Each : Close)
    {
        FOne& One = Cars[Each.Value];
        const double Away = One.Dressed ? Each.Key / .8 : Each.Key;
        if (GBody && Near.Num() < Most && Away < (One.Dressed ? UndressAt : DressAt))
        {
            Near.Add(Each.Value);
            One.bShades = Away < (One.bShades ? ShadeUntil : ShadeAt);
            for (int32 Which = 0; Which < 3; ++Which) if (UStaticMeshComponent* const Part = One.Parts[Which].Get()) Part->SetCastShadow(One.bShades);
        }
        if (GBody && Paint && Numbered < (Most == MostDressed ? MostPlates : FewPlates) && Away < (One.Sign.IsValid() ? PlateUntil : PlateAt)) { ++Numbered; One.bPlate = true; }
        if (GShape && One.Kit != INDEX_NONE && Fitted < (Most == MostDressed ? MostKits : FewKits) && Away < (One.Parts[3].IsValid() ? KitUntil : KitAt))
        {
            ++Fitted;
            One.bKit = true;
            One.bKitShades = Away < (One.bKitShades ? KitShadeUntil : KitShadeAt);
            if (UStaticMeshComponent* const Part = One.Parts[3].Get()) Part->SetCastShadow(One.bKitShades);
        }
    }
}

void UPalmCarBody::Tick(float)
{
    using namespace PalmCarSkin;
    UWorld* const World = GetWorld();
    // The parked cars do not tick, and the rain and the hours go on.
    if (World && GFrameCounter % 8 == 0)
        for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(World))
            if (const APalmVehicle* const Car = Each.Get(); Car && (Car->ActorHasTag(TEXT("Calima")) || Car->ActorHasTag(TEXT("PalmEV"))))
                PalmCalima::Refresh(UPalmCarSignals::LookOf(*Car).Pieces[0]);
    if (!World || (!bBegun && !GCoat && !GBody && !GShape)) return;
    const bool bMay = Black.Look(World);
    if (!bBegun) Begin();
    const bool bCoat = GCoat != 0;
    if (!bCoat && bCoats)
    {
        for (FOne& One : Cars) { Undress(One, true); Strip(One); }
        UE_LOG(LogTemp, Display, TEXT("PALM_CARBODY coat=0 cars=%d"), Cars.Num());
    }
    if (bCoats != bCoat) bTold = false;
    bCoats = bCoat;
    if (!Ready || !Work.IsCompleted()) return;

    const double Now = FPlatformTime::Seconds();
    const TArray<TWeakObjectPtr<APalmVehicle>>& All = UPalmRoster::Cars(World);
    if (Met >= All.Num() && Now > NextCount) { Met = 0; NextCount = Now + 4.; }       // one that had no body yet may have it now
    for (int32 Steps = 0; Met < All.Num() && Steps < 16; ++Met, ++Steps)
        if (APalmVehicle* const Car = All[Met].Get(); Car && !Cars.ContainsByPredicate([Car](const FOne& One) { return One.Car.Get() == Car; })) Meet(*Car);
    if (Cars.RemoveAll([](const FOne& One) { return !One.Car.IsValid(); }) > 0) { Near.Reset(); NextLook = 0.; }      // it holds numbers of the list
    if (!bMay || (Cars.IsEmpty() && Ready->Studio->Fleet.IsEmpty())) return;

    if (!Noise)
    {
        Noise = Hang(Ready->Noise, PalmCarShapes::NoiseSize, PalmCarShapes::NoiseSize, TA_Wrap);
        return;
    }
    const FPalmCityState& City = PalmCity::Now(World);
    const float Wet = FMath::RoundToFloat(FMath::Clamp(FMath::Max(City.Rain * 1.4f, City.Wet * .8f), 0.f, 1.f) * 16.f) / 16.f;
    Dull = FMath::RoundToFloat(City.Darkness * 8.f) / 8.f * GNight;
    Sky = (1.f - FMath::RoundToFloat(City.Darkness * 8.f) / 8.f) * GCoatSky;
    Ready->Studio->Tick(*World, this, Noise.Get(), Paint.Get(), Trim.Get(), Wet, FMath::RoundToFloat(City.Darkness * 16.f) / 16.f, Sky, Black.bNow);
    if (Cars.IsEmpty()) return;
    // Behind the black picture as many as there is time for, later one a frame.
    if (bCoat)
    {
        int32 Done = 0, Slots = 0;
        bool bLeft = false;
        for (FOne& One : Cars)
        {
            if (!One.bCoated)
            {
                if (Done > 0 && (!Black.bNow || FPlatformTime::Seconds() - Now > .012)) { bLeft = true; break; }
                Wear(One, Wet);
                ++Done;
            }
            Slots += One.Coats.Num();
        }
        if (Done > 0) PalmCity::Did(TEXT("car paint"));
        if (!bLeft && !bTold)
        {
            bTold = true;
            int32 With = 0;
            for (const FOne& One : Cars) With += One.Kit != INDEX_NONE;
            UE_LOG(LogTemp, Display, TEXT("PALM_CARBODY coat=1 paint=%s cars=%d slots=%d waiting=%d with_kit=%d drawn_ms=%.0f"), Paint ? TEXT("new") : TEXT("old"), Cars.Num(), Slots, Waiting, With, Ready->Ms);
        }
        if (bLeft) return;
    }
    const bool bStamped = Stamping.IsCompleted();
    if (Black.bNow && Trim)        // so that none of them has to be made while he looks on
    {
        const auto Late = [Now] { return FPlatformTime::Seconds() - Now > .012; };
        for (int32 I = 0; GBody && I < Shapes.Num(); ++I) if (!Shapes[I]) { Shape(I / 3, I % 3); if (Late()) return; }
        for (int32 I = 0; GShape && I < KitCount; ++I) if (!KitShapes[I]) { KitShape(I); if (Late()) return; }
        for (int32 I = 0; GBody && Paint && bStamped && I < PlateShapes.Num(); ++I) if (!PlateShapes[I]) { PlateShape(I / 2, I % 2 != 0); if (Late()) return; }
        for (int32 I = 0; GBody && Paint && bStamped && I < Pictures.Num(); ++I) if (!Pictures[I]) { Picture(I); if (Late()) return; }
    }

    for (int32 Each = FMath::Min(3, Cars.Num()); Each > 0; --Each) Look(Cars[Turn = (Turn + 1) % Cars.Num()], Wet);
    for (const int32 I : Near) if (Cars.IsValidIndex(I)) Look(Cars[I], Wet);
    for (FOne& One : Cars) if (const APalmVehicle* const Car = One.bKit ? One.Car.Get() : nullptr; Car && FPalmCarPaint::SkinOf(*Car).Hurt != One.Hurt) Look(One, Wet);        // a dam would hang before a dent

    const APlayerController* const PC = World->GetFirstPlayerController();
    const FVector Was = Eye;
    if (PC && PC->PlayerCameraManager) Eye = PC->PlayerCameraManager->GetCameraLocation();
    const bool bCut = FVector::DistSquared(Eye, Was) > Cut * Cut, bMine = Trim && (GBody || GShape);
    if (bMine && (bCut || Now >= NextLook)) { NextLook = Now + .2; Choose(); }
    if (!GBody || !Trim) Near.Reset();
    // A piece a frame; with another camera the two cars before it at once, and all the kits.
    int32 Steps = bCut ? 6 : 1;
    for (int32 I = 0; I < Cars.Num(); ++I)
    {
        FOne& One = Cars[I];
        if (One.Dressed && !Near.Contains(I)) { Undress(One, false); if (!bCut) return; }
        if (const bool bSign = One.bPlate && bMine && GBody && bStamped && Noise && !One.bTorn && !One.bBurnt; bSign != One.Sign.IsValid())
        {
            if (!bSign) Unscrew(One); else if (!Screw(One)) One.bPlate = false;
            if (!bCut && !Black.bNow) return;
        }
        const bool bHas = One.Parts[3].IsValid(), bWants = One.bKit && bMine && GShape && One.Kit != INDEX_NONE && !One.bTorn && !One.bBurnt;
        if (bHas == bWants) continue;
        if (bHas) Unbolt(One, 3); else if (!Bolt(One, 3)) One.Kit = INDEX_NONE;         // it would fail in the next frame, too
        if (!bCut && !Black.bNow) return;
    }
    for (const int32 I : Near)
        while (Steps > 0 && Cars.IsValidIndex(I) && Cars[I].Dressed < 3 && !Cars[I].bTorn && !Cars[I].bBurnt) { Bolt(Cars[I], Cars[I].Dressed++); --Steps; }
}

void UPalmCarBody::Tell() const
{
    int32 Coated = 0, Fitted = 0, Numbered = 0;
    FString Names;
    for (const FOne& One : Cars)
    {
        Coated += One.bCoated;
        Fitted += One.Parts[3].IsValid();
        Numbered += One.Plates[0].IsValid();
        if (One.Dressed && One.Car.IsValid()) Names += (Names.IsEmpty() ? TEXT("") : TEXT(",")) + One.Car->GetDisplayName();
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_CARBODY now cars=%d coated=%d parts_on=%s kits_on=%d plates_on=%d wet=%.2f"), Cars.Num(), Coated, Names.IsEmpty() ? TEXT("none") : *Names, Fitted, Numbered, Cars.IsEmpty() ? 0.f : Cars[0].Wet);
}

void UPalmCarBody::Deinitialize()
{
    if (Work.IsValid()) Work.Wait();
    if (Stamping.IsValid()) Stamping.Wait();
    Cars.Empty();
    Near.Empty();
    Ready.Reset();
    Super::Deinitialize();
}
