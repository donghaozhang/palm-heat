#include "PalmWalls.h"

#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmMapBeachTraffic.h"
#include "PalmModel.h"
#include "PalmPaper.h"
#include "PalmWallPack.h"
#include "PalmWestEnd.h"
#include "Async/ParallelFor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "MaterialShared.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "PixelFormat.h"
#include "TextureResource.h"
#include "UObject/UObjectIterator.h"
#if __has_include("PalmFrontage.h")
#include "PalmFrontage.h"
#endif
#if __has_include("PalmRoofs.h")
#include "PalmRoofs.h"
#endif

namespace
{
TAutoConsoleVariable<int32> CVarWalls(TEXT("palm.Walls"), 1, TEXT("1 = old bills, graffiti, mended plaster, rain marks and mud on the walls of the back streets. 0 = bare walls, as the map has them."));
TAutoConsoleVariable<int32> CVarWallsHow(TEXT("palm.Walls.How"), 1, TEXT("1 = they are laid on the wall and take its light and its rain. 0 = thin sheets before it, without the dirt. Read when they are put up."));
TAutoConsoleVariable<float> CVarWallsMuch(TEXT("palm.Walls.Much"), 1.f, TEXT("How many bills and graffiti there are, times this, 0 to 2. Read when they are put up."));

const TCHAR* const PaintPaths[] = {TEXT("/Game/PalmHeat/Ground/Materials/M_PG_DecalCNR.M_PG_DecalCNR"), TEXT("/Game/PalmHeat/World/Materials/M_Palm_Masked.M_Palm_Masked")};
const FName GardenName(TEXT("PalmEdgeWalls"));

constexpr float Grid = 40.f;            // how far apart the rays are
constexpr float Before = 45.f;          // and how far from the wall they begin
constexpr double Reach = 30000.;        // walls farther off than that wait until he comes
constexpr double Longest = 3600.;       // of one mesh
constexpr double Large = 1800.;         // of wall for one large painting of either sort
constexpr double OffRoad = 3200.;       // a house that begins farther from the kerb is not looked at

struct FPaneRow { const TCHAR* Mesh; float X, Y, Z, Yaw, Wide, High; int32 Kind; };
const FPaneRow Panes[] = {
#define PALM_FAR_WINDOW(Mesh, X, Y, Z, Yaw, Wide, High, Kind) {TEXT(Mesh), X, Y, Z, Yaw, Wide, High, Kind},
#include "PalmMapBeach_Far.inl"
    {nullptr, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0}};

// One side of a house, in the space of its mesh: the windows in one plane.
struct FSide
{
    FVector Out = FVector::ForwardVector, Right = FVector::LeftVector;
    double Off = 0., R0 = 1.e9, R1 = -1.e9;
    TArray<FPalmWallBox> Panes;         // to the right and up from the middle of the mesh
    TArray<int32> Kinds;                // 0 a window, 1 a small one, 2 of a shop, 3 a door
};
using FSides = TMap<FName, TArray<FSide>>;
FSides ReadSides()
{
    FSides All;
    for (const FPaneRow& Row : Panes)
    {
        if (!Row.Mesh) break;
        const double Yaw = FMath::DegreesToRadians(double(Row.Yaw));
        const FVector Out(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.), Right(Out.Y, -Out.X, 0.), At(Row.X, Row.Y, Row.Z);
        TArray<FSide>& Its = All.FindOrAdd(FName(Row.Mesh));
        const double Off = At | Out, R = At | Right;
        FSide* Side = Its.FindByPredicate([&](const FSide& S) { return (S.Out | Out) > .999 && FMath::Abs(S.Off - Off) < 20.; });
        if (!Side)
        {
            Side = &Its.AddDefaulted_GetRef();
            Side->Out = Out; Side->Right = Right; Side->Off = Off;
        }
        Side->R0 = FMath::Min(Side->R0, R - Row.Wide * .5);
        Side->R1 = FMath::Max(Side->R1, R + Row.Wide * .5);
        Side->Panes.Add({float(R - Row.Wide * .5), Row.Z - Row.High * .5f, float(R + Row.Wide * .5), Row.Z + Row.High * .5f});
        Side->Kinds.Add(Row.Kind);
    }
    return All;
}

// A game that was packed without this shader would show nothing at all.
bool CanLieOnWalls(const UMaterialInterface* Paint)
{
    const FMaterialResource* const Its = Paint ? Paint->GetMaterialResource(GMaxRHIShaderPlatform) : nullptr;
    const FMaterialShaderMap* const Map = Its ? Its->GetGameThreadShaderMap() : nullptr;
    const FMeshMaterialShaderMap* const Of = Map ? Map->GetMeshShaderMap(FHashedName(TEXT("FLocalVertexFactory"))) : nullptr;
    return Of && Of->HasShader(FHashedName(TEXT("FMeshDecalsPS")), 0);
}

UTexture2D* Picture(EPixelFormat Format, int32 Side, const TArray<TArray<uint8>>& Copies, bool bColour)
{
    UTexture2D* const Made = Copies.Num() ? UTexture2D::CreateTransient(Side, Side, Format) : nullptr;
    if (!Made || !Made->GetPlatformData() || Made->GetPlatformData()->Mips.Num() < 1) return nullptr;
    Made->SRGB = bColour;
    Made->NeverStream = true;
    Made->Filter = TextureFilter::TF_Default;       // walls are looked at along rather than straight
    Made->AddressX = TextureAddress::TA_Clamp;
    Made->AddressY = TextureAddress::TA_Clamp;
    for (int32 M = 0; M < Copies.Num(); ++M)
    {
        if (M > 0) Made->GetPlatformData()->Mips.Add(new FTexture2DMipMap(FMath::Max(1, Side >> M), FMath::Max(1, Side >> M), 1));
        FTexture2DMipMap& Mip = Made->GetPlatformData()->Mips[M];
        void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
        Data = Mip.BulkData.Realloc(Copies[M].Num());
        FMemory::Memcpy(Data, Copies[M].GetData(), Copies[M].Num());
        Mip.BulkData.Unlock();
    }
    Made->UpdateResource();
    return Made;
}

TArray<uint8> Plain(const TArray<FColor>& From)
{
    TArray<uint8> Is;
    Is.SetNumUninitialized(From.Num() * sizeof(FColor));
    FMemory::Memcpy(Is.GetData(), From.GetData(), Is.Num());
    return Is;
}
// The first copy is as large as all the others together three times: in strips, on as many threads.
TArray<uint8> InStrips(const TArray<FColor>& From, int32 Side, bool bWays)
{
    const auto Pack = [bWays](TConstArrayView<FColor> Px, int32 Wide, int32 High) { return bWays ? PalmWallPack::Ways(Px, Wide, High) : PalmWallPack::Colours(Px, Wide, High); };
    const int32 Many = Side >= 1024 ? 8 : 1, High = Side / Many;
    if (Many == 1) return Pack(From, Side, Side);
    TArray<TArray<uint8>> Strips;
    Strips.SetNum(Many);
    ParallelFor(TEXT("PalmWallPack"), Many, 1, [&](int32 I) { Strips[I] = Pack(MakeArrayView(From).Slice(I * High * Side, High * Side), Side, High); }, EParallelForFlags::BackgroundPriority);
    TArray<uint8> Is;
    Is.Reserve(Strips[0].Num() * Many);
    for (const TArray<uint8>& Each : Strips) Is.Append(Each);
    return Is;
}

// What is only a veil: a sheet that is cut out hard cannot show it.
bool IsVeil(const FPalmWallFace& F)
{
    const FVector2f At = (F.Uv[0] + F.Uv[1] + F.Uv[2]) * (PalmWallArt::Side / 3.f);
    for (const EPalmWall Kind : {EPalmWall::Drip, EPalmWall::Foot, EPalmWall::Bleach, EPalmWall::Grime, EPalmWall::Shade})
        for (int32 I = 0; I < PalmWallArt::Num(Kind); ++I)
            if (const FIntRect Cell = PalmWallArt::At(Kind, I); At.X >= Cell.Min.X && At.X <= Cell.Max.X && At.Y >= Cell.Min.Y && At.Y <= Cell.Max.Y) return true;
    return false;
}

/** From the plan of a wall into the measure of a mesh. bApart: each sheet a little farther out than those below it; otherwise the later one is drawn over the earlier. */
void Cast(FPalmModel& To, const TArray<FPalmWallFace>& From, float Off, int32 Slot, bool bApart)
{
    struct FLaid { FPalmWallBox Box; int32 Layer; };
    TArray<FLaid> Laid;
    int32 Layer = 0;
    bool bSkip = false;
    for (int32 I = 0; I < From.Num(); ++I)
    {
        const FPalmWallFace& F = From[I];
        if (bApart && I % 2 == 0)
        {
            // Two triangles are one piece.
            bSkip = IsVeil(F);
            Layer = 0;
            FPalmWallBox Box{F.P[0].X, F.P[0].Y, F.P[0].X, F.P[0].Y};
            for (int32 K = 0; K < 6 && I + K / 3 < From.Num(); ++K)
            {
                const FVector3f& P = From[I + K / 3].P[K % 3];
                Box = {FMath::Min(Box.R0, P.X), FMath::Min(Box.U0, P.Y), FMath::Max(Box.R1, P.X), FMath::Max(Box.U1, P.Y)};
            }
            if (!bSkip)
            {
                for (const FLaid& Each : Laid) if (Each.Box.Meets(Box, -.5f)) Layer = FMath::Max(Layer, Each.Layer + 1);
                Laid.Add({Box, Layer});
            }
        }
        if (bSkip) continue;
        FPalmFace& Is = To.Faces.AddDefaulted_GetRef();
        for (int32 K = 0; K < 3; ++K)
        {
            const int32 Of = K ? 3 - K : 0;     // the other way round, as the mesh wants them
            Is.P[K] = FVector3f(Off + Layer * .3f + F.P[Of].Z, -F.P[Of].X, F.P[Of].Y);
            Is.Uv[K] = F.Uv[Of];
        }
        Is.Slot = Slot;
    }
}

bool IsSeen(const UPrimitiveComponent& Part)
{
    const AActor* const Of = Part.GetOwner();
    return Part.IsA<UMeshComponent>() && Part.IsVisible() && (!Of || !Of->IsHidden());
}

FAutoConsoleCommandWithWorld CmdWallsCheck(TEXT("palm.Walls.Check"), TEXT("Counts the bills and graffiti that lie more than two deep, touch a window or a door, reach past the end of their wall or hang in the air."),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World) { if (UPalmWalls* const Walls = World ? World->GetSubsystem<UPalmWalls>() : nullptr) Walls->Check(); }));
}

struct UPalmWalls::FArt
{
    FPalmLetters Letters;
    bool bPacked = true;
    TArray<TArray<uint8>> Colours, Ways, Smooth;
    double Took = 0.;
};

struct UPalmWalls::FMade
{
    FPalmCast Flat, Loose;
    TArray<FPalmWallBox> Sheets;
    FIntVector Faults = FIntVector::ZeroValue;
    int32 Bills = 0, Paints = 0, Rest = 0, Skipped = 0;
};

void UPalmWalls::Deinitialize()
{
    Holder = nullptr;       // it goes with the world, and so do they
    Clear();
    Super::Deinitialize();
}

void UPalmWalls::Clear()
{
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    Pictures.Reset();
    Paints.Reset();
    Art.Reset();            // the background keeps its own hold on it
    Work = UE::Tasks::FTask();
    Walls.Reset();
    Planned.Reset();
    Garden.Reset();
    Unseen.Reset();
    Stage = EStage::Waits;
    Now = INDEX_NONE;
    Turn = Rays = Seen = 0;
    Soaked = -1.f;
    Raised = 0;
    RushTill = SoakAt = SeekAt = GardenAt = StandAt = OpenAt = HangAt = TellAt = OffAt = Took = Slowest = Seconds = 0.;
    bHidden = bHouses = bGarden = bStand = bBuilt = false;
}

bool UPalmWalls::Start()
{
    if (Base.Num() == 0) for (const TCHAR* const Path : PaintPaths) Base.Add(LoadObject<UMaterialInterface>(nullptr, Path));
    const bool bCan = CanLieOnWalls(Base[0]);
    bOnWall = bCan && CVarWallsHow.GetValueOnGameThread() != 0;
    Holder = (bOnWall || Base[1]) ? PalmTinyHolder(*GetWorld()) : nullptr;
    if (!Holder)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_WALLS no paint decal=%d shader=%d cut=%d, the walls stay bare"), Base[0] ? 1 : 0, bCan ? 1 : 0, Base[1] ? 1 : 0);
        bFailed = true;
        return false;
    }
    Art = MakeShared<FArt, ESPMode::ThreadSafe>();
    Art->bPacked = GPixelFormats[PF_DXT5].Supported && GPixelFormats[PF_BC5].Supported;
    FPalmLetters& Letters = Art->Letters;
    Letters.Wide = 768;
    Letters.High = 112;
    for (const TCHAR* const Each : PalmWallArt::Words()) Letters.Words.Add(Each);
    PalmCity::Did(TEXT("wall words"));
    if (!FPalmPaper::Letters(*GetWorld(), PalmWallArt::Words(), FIntPoint(Letters.Wide, Letters.High), Letters.Ink))
    {
        // Without a picture there is nobody to see them, either.
        UE_LOG(LogTemp, Display, TEXT("PALM_WALLS no words, the walls stay bare"));
        Clear();
        bFailed = true;
        return false;
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_WALLS start on_wall=%d shader=%d packed=%d words=%d parts=%d black=%d"), bOnWall ? 1 : 0, bCan ? 1 : 0, Art->bPacked ? 1 : 0, Letters.Words.Num(), PalmWallArt::Parts(), Black.bNow ? 1 : 0);
    Work = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Into = Art]()
    {
        const double From = FPlatformTime::Seconds();
        constexpr int32 Side = PalmWallArt::Side, Half = Side / 2;
        Into->Letters.Measure();
        FPalmPicture Whole, Lean;
        Whole.Start(Side, Side);
        Lean.Start(Half, Half, FColor(128, 128, 255, 40));
        ParallelFor(TEXT("PalmWallArt"), PalmWallArt::Parts(), 1, [&](int32 I)
            {
                PalmWallArt::Paint(Whole, Into->Letters, I);
                PalmWallArt::Relief(Whole, Lean, I);
            }, EParallelForFlags::Unbalanced | EParallelForFlags::BackgroundPriority);
        TArray<TArray<FColor>> Copies = Whole.Copies();
        Whole.Px.Empty();
        PalmWallPack::Bleed(Copies, Side, Side);
        for (int32 M = 0; M < Copies.Num(); ++M)
        {
            Into->Colours.Add(Into->bPacked ? InStrips(Copies[M], FMath::Max(1, Side >> M), false) : Plain(Copies[M]));
            Copies[M].Empty();
        }
        Copies = Lean.Copies();
        for (int32 M = 0; M < Copies.Num(); ++M)
        {
            const int32 Its = FMath::Max(1, Half >> M);
            Into->Ways.Add(Into->bPacked ? InStrips(Copies[M], Its, true) : Plain(Copies[M]));
            if (M > 0) Into->Smooth.Add(Into->bPacked ? InStrips(Copies[M], Its, false) : Plain(Copies[M]));
        }
        Into->Took = FPlatformTime::Seconds() - From;
    }, UE::Tasks::ETaskPriority::BackgroundNormal);
    return true;
}

bool UPalmWalls::Dye()
{
    const bool bPacked = Art->bPacked;
    constexpr int32 Side = PalmWallArt::Side;
    switch (Pictures.Num())
    {
    case 0: Pictures.Add(Picture(bPacked ? PF_DXT5 : PF_B8G8R8A8, Side, Art->Colours, true)); Art->Colours.Empty(); break;
    case 1: Pictures.Add(Picture(bPacked ? PF_BC5 : PF_B8G8R8A8, Side / 2, Art->Ways, false)); Art->Ways.Empty(); break;
    case 2: Pictures.Add(Picture(bPacked ? PF_DXT5 : PF_B8G8R8A8, Side / 4, Art->Smooth, false)); Art->Smooth.Empty(); break;
    default:
        for (int32 I = 0; I < 2; ++I)
        {
            UMaterialInstanceDynamic* const Made = Base[I] ? UMaterialInstanceDynamic::Create(Base[I], this) : nullptr;
            Paints.Add(Made);
            if (!Made) continue;
            Made->SetTextureParameterValue(TEXT("Albedo"), Pictures[0]);
            Made->SetTextureParameterValue(TEXT("Normals"), Pictures[1]);
            Made->SetVectorParameterValue(TEXT("UVScale"), FLinearColor(1.f, 1.f, 0.f, 0.f));
            Made->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor(0.f, 0.f, 0.f, 0.f));
            if (I == 0)
            {
                Made->SetTextureParameterValue(TEXT("SurfaceMask"), Pictures[2]);
                Made->SetScalarParameterValue(TEXT("UseSurfaceMask"), 1.f);
                continue;
            }
            Made->SetVectorParameterValue(TEXT("Glow"), FLinearColor::Black);
            Made->SetScalarParameterValue(TEXT("Metallic"), 0.f);
            Made->SetScalarParameterValue(TEXT("Opacity"), 1.f);
            Made->SetScalarParameterValue(TEXT("UseSurfaceMask"), 0.f);
        }
        Took = Art->Took;
        Art.Reset();
        Soak();
        // As wide as the graphics card has them, which may be told to take less.
        const auto Wide = [this](int32 I) { return Pictures[I] && Pictures[I]->GetResource() ? int32(Pictures[I]->GetResource()->GetSizeX()) : 0; };
        UE_LOG(LogTemp, Display, TEXT("PALM_WALLS painted ms=%.0f sheet=%d colours=%d lean=%d smooth=%d black=%d"), Took * 1000., Side, Wide(0), Wide(1), Wide(2), Black.bNow ? 1 : 0);
        return true;
    }
    PalmCity::Did(TEXT("wall picture"));
    if (!Pictures.Last()) { bFailed = true; return true; }
    return false;
}

void UPalmWalls::Soak()
{
    const FPalmCityState& City = PalmCity::Now(GetWorld());
    const float Want = FMath::RoundToFloat(FMath::Clamp(FMath::Max(City.Wet, City.Rain * .8f), 0.f, 1.f) * 6.f) / 6.f;
    if (Want == Soaked) return;
    Soaked = Want;
    const FLinearColor Tint = FMath::Lerp(FLinearColor(1.f, 1.f, 1.f), FLinearColor(.56f, .57f, .61f), Want);
    for (UMaterialInstanceDynamic* const Paint : Paints)
    {
        if (!Paint) continue;
        Paint->SetVectorParameterValue(TEXT("Tint"), Tint);
        Paint->SetVectorParameterValue(TEXT("MaskMinimum"), FLinearColor(0.f, 0.f, 0.f, FMath::Lerp(.04f, .5f, Want)));
        Paint->SetVectorParameterValue(TEXT("MaskMaximum"), FLinearColor(1.f, 1.f, 1.f, FMath::Lerp(.62f, .93f, Want)));
        Paint->SetScalarParameterValue(TEXT("Roughness"), FMath::Lerp(.78f, .3f, Want));
    }
}

UPalmWalls::FWall& UPalmWalls::Add(UPrimitiveComponent& House, const FVector& Out, const FVector& At)
{
    FWall& Wall = Walls.AddDefaulted_GetRef();
    Wall.At = FTransform(FRotator(0., Out.Rotation().Yaw, 0.), At);
    Wall.House = &House;
    return Wall;
}

void UPalmWalls::Renew(FWall& Wall)
{
    for (const TWeakObjectPtr<UStaticMeshComponent>& Part : {Wall.Flat, Wall.Loose}) if (Part.IsValid()) Part->DestroyComponent();
    Wall.On = Wall.As;
    Wall.At.SetLocation(Wall.Stood);
    Wall.Of = Wall.House;
    Wall.Is = Wall.House.IsValid() && Wall.House->IsVisible() && Wall.Tries++ < 40 ? FWall::Fresh : FWall::Bare;
    Wall.Asked = INDEX_NONE;
    Wall.bBlind = false;
    Wall.Free = Wall.Shut = Wall.Air = 0;
    Wall.Cells.Empty();
    Wall.Taken.Empty();
    Wall.Sheets.Empty();
}

void UPalmWalls::Watch(double Time)
{
    if (Time < StandAt) return;
    StandAt = Time + .5;
    // What was hidden may have been shown since, and stops a look again; and garden walls that have been built anew are looked for anew.
    Unseen.RemoveAll([](const TWeakObjectPtr<UPrimitiveComponent>& Each) { const UPrimitiveComponent* const Its = Each.Get(); return !Its || IsSeen(*Its); });
    if (bGarden && !Garden.IsValid()) bGarden = false;
    bool bThere = true;
    uint32 Count = Raised;
#if __has_include("PalmFrontage.h")
    const UPalmFrontage* const Fronts = GetWorld()->GetSubsystem<UPalmFrontage>();
    bThere &= !Fronts || Fronts->IsSettled();
#endif
#if __has_include("PalmRoofs.h")
    const UPalmRoofs* const Roofs = GetWorld()->GetSubsystem<UPalmRoofs>();
    Count = Roofs ? Roofs->Raised() : 0;
    bThere &= !Roofs || Count > 0;
#endif
    if (bThere && (!bBuilt || Count != Raised))
    {
        // What was asked before that is asked again.
        for (FWall& Wall : Walls) if (!Wall.bGarden && (Wall.Is == FWall::Hung || Wall.Is == FWall::Bare)) Renew(Wall);
        RushTill = FMath::Max(RushTill, Time + 4.);
    }
    if (bThere) Raised = Count;
    bBuilt = bThere;
    // They may be switched off, or never come.
    bStand = bThere || (OpenAt > 0. && Time - OpenAt > 12.);
}

void UPalmWalls::FindHouses()
{
    bHouses = true;
    const FSides All = ReadSides();
    if (All.Num() == 0) return;
    int32 Houses = 0;
    for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
    {
        UStaticMeshComponent* const House = *It;
        if (House->GetWorld() != GetWorld() || !House->GetStaticMesh() || House->IsA<UInstancedStaticMeshComponent>() || !House->IsRegistered()) continue;
        const TArray<FSide>* const Sides = All.Find(House->GetStaticMesh()->GetFName());
        if (!Sides || !House->IsVisible()) continue;
        ++Houses;
        const FTransform& Its = House->GetComponentTransform();
        const double Size = Its.GetScale3D().X;
        for (const FSide& Side : *Sides)
        {
            // The wall goes on past its last windows; the rays find out how far.
            const double R0 = Side.R0 - 260., Wide = (Side.R1 - Side.R0 + 520.) * Size;
            if (Side.R1 - Side.R0 < 160.) continue;
            const int32 Many = FMath::Max(1, FMath::CeilToInt32(Wide / Longest));
            const FVector Out = Its.TransformVectorNoScale(Side.Out).GetSafeNormal2D();
            for (int32 I = 0; I < Many; ++I)
            {
                const double From = R0 + Wide / Size * I / Many;
                FWall& Wall = Add(*House, Out, Its.TransformPosition(Side.Out * Side.Off + Side.Right * From));
                Wall.On.Long = float(Wide / Many);
                Wall.On.High = 300.f;
                for (int32 K = 0; K < Side.Panes.Num(); ++K)
                {
                    const FPalmWallBox& P = Side.Panes[K];
                    const bool bDoor = Side.Kinds[K] >= 2;
                    FPalmWallBox Box{float((P.R0 - From) * Size) - 4.f, bDoor ? -20.f : P.U0 * float(Size) - 4.f, float((P.R1 - From) * Size) + 4.f, P.U1 * float(Size) + 4.f};
                    if (Box.R1 < 0.f || Box.R0 > Wall.On.Long || Box.U0 > 1500.f) continue;
                    if (bDoor) { Box.R0 -= 14.f; Box.R1 += 14.f; } else Wall.On.Sills.Add(Box);
                    Wall.On.Not.Add(Box);
                }
            }
        }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_WALLS houses=%d shapes=%d walls=%d"), Houses, All.Num(), Walls.Num());
}

bool UPalmWalls::FindGarden()
{
    UInstancedStaticMeshComponent* Its = nullptr;
    for (TObjectIterator<UInstancedStaticMeshComponent> It; It && !Its; ++It)
        if (It->GetFName() == GardenName && It->GetWorld() == GetWorld() && It->GetStaticMesh() && It->GetInstanceCount() > 0) Its = *It;
    if (!Its) return false;
    Garden = Its;
    const FBox Box = Its->GetStaticMesh()->GetBoundingBox();
    const int32 First = Walls.Num();
    struct FPiece { FVector A, B, Out; double Long, High; int32 Next = INDEX_NONE; bool bFirst = true; };
    for (const double Side : {1., -1.})
    {
        TArray<FPiece> Pieces;
        for (int32 K = 0; K < Its->GetInstanceCount(); ++K)
        {
            FTransform T;
            if (!Its->GetInstanceTransform(K, T, true)) continue;
            // From its left end to its right one, for whoever stands before that side.
            const double X = Side > 0. ? Box.Max.X : Box.Min.X;
            FPiece Is;
            Is.Out = (T.GetUnitAxis(EAxis::X) * Side).GetSafeNormal2D();
            Is.A = T.TransformPosition(FVector(X, Side > 0. ? Box.Max.Y : Box.Min.Y, 0.));
            Is.B = T.TransformPosition(FVector(X, Side > 0. ? Box.Min.Y : Box.Max.Y, 0.));
            Is.Long = FVector::Dist2D(Is.A, Is.B);
            Is.High = Box.Max.Z * T.GetScale3D().Z;
            if (Is.Long > 60.) Pieces.Add(Is);
        }
        // Pieces that go on in one line, on level ground and equally high, are one wall.
        for (int32 I = 0; I < Pieces.Num(); ++I)
            for (int32 J = 0; J < Pieces.Num(); ++J)
            {
                FPiece& This = Pieces[I];
                FPiece& That = Pieces[J];
                if (I == J || !That.bFirst || FVector::DistSquared2D(This.B, That.A) > 144. || FMath::Abs(This.B.Z - That.A.Z) > 4. || FMath::Abs(This.High - That.High) > 5. || (This.Out | That.Out) < .9998) continue;
                This.Next = J;
                That.bFirst = false;
                break;
            }
        for (const FPiece& Start : Pieces)
        {
            if (!Start.bFirst) continue;
            // Its other side looks away from the road, where nobody comes.
            double Here = 0., There = 0.;
            const FVector Middle = (Start.A + Start.B) * .5;
            PalmBeachTraffic::OnCarriageway(Middle.X + Start.Out.X * 300., Middle.Y + Start.Out.Y * 300., &Here);
            PalmBeachTraffic::OnCarriageway(Middle.X - Start.Out.X * 300., Middle.Y - Start.Out.Y * 300., &There);
            if (Here > There + 100.) continue;
            FWall* Wall = nullptr;
            for (const FPiece* Each = &Start; Each; Each = Each->Next == INDEX_NONE ? nullptr : &Pieces[Each->Next])
            {
                if (!Wall || Wall->On.Long + Each->Long > Longest)
                {
                    Wall = &Add(*Its, Each->Out, Each->A);
                    Wall->bGarden = true;
                    Wall->On.bEdge = true;
                    Wall->On.High = float(Each->High);
                }
                Wall->On.Long += float(Each->Long);
            }
        }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_WALLS garden pieces=%d walls=%d"), Its->GetInstanceCount(), Walls.Num() - First);
    return true;
}

void UPalmWalls::Shops(FWall& Wall) const
{
    const UPalmWestEnd* const West = GetWorld()->GetSubsystem<UPalmWestEnd>();
    double Near = 1.e9;
    const FVector Middle = Wall.At.TransformPosition(FVector(0., -Wall.On.Long * .5, 0.));
    if (West)
        for (const FPalmShopSite& Site : West->Sites())
        {
            Near = FMath::Min(Near, FVector::Dist2D(Site.At.GetLocation(), Middle));
            const FVector Its = Wall.At.InverseTransformPosition(Site.At.GetLocation());
            if (FMath::Abs(Its.X) > 170. || (Site.At.GetUnitAxis(EAxis::X) | Wall.At.GetUnitAxis(EAxis::X)) < .9) continue;
            // It is six metres wide; some have pictures on the bare wall to their right.
            const FPalmWallBox Box{float(-Its.Y) - 330.f, -40.f, float(-Its.Y) + (Site.Gap > 0.f ? 320.f + Site.Gap : 330.f), 345.f};
            if (Box.R1 > 0.f && Box.R0 < Wall.On.Long) Wall.On.Not.Add(Box);
        }
    // Where there are small shops there are people with paste and paint. Elsewhere only the rain has been.
    const float Much = FMath::Clamp(CVarWallsMuch.GetValueOnGameThread(), 0.f, 2.f), Busy = FMath::GetMappedRangeValueClamped(FVector2f(5500.f, 16000.f), FVector2f(1.f, .12f), float(Near));
    Wall.On.Bills = Much * Busy * (Wall.bGarden ? 1.f : .9f);
    Wall.On.Paint = Much * Busy * (Wall.bGarden ? 1.f : .6f);
    Wall.On.Dirt = Wall.bGarden ? FMath::Lerp(.55f, 1.f, Busy) : 1.f;
    // Every eighteen metres of a street are good for one large painting of either sort, and the place says which: so none comes back before it is out of sight.
    const FVector At = Wall.At.GetLocation(), Out = Wall.At.GetUnitAxis(EAxis::X);
    const double Along = At | -Wall.At.GetUnitAxis(EAxis::Y);
    const int32 First = FMath::CeilToInt32(Along / Large - .5), Line = FMath::RoundToInt32((At | Out) / 2500.) * 5 + FMath::RoundToInt32(Out.Rotation().Yaw / 90.) * 3;
    Wall.On.Big = 24000 + First + Line;
    Wall.On.Bigs = FMath::CeilToInt32((Along + Wall.On.Long) / Large - .5) - First;
}

UPalmWalls::EHit UPalmWalls::Ask(const FWall& Wall, float R, float U, float From, float To, FDepth& Met)
{
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmWalls), true);
    for (const TWeakObjectPtr<UPrimitiveComponent>& Each : Unseen) if (const UPrimitiveComponent* const Its = Each.Get()) Params.AddIgnoredComponent(Its);
    const FVector A = Wall.At.TransformPosition(FVector(From, -R, U)), B = Wall.At.TransformPosition(FVector(To, -R, U));
    Met = FDepth();
    for (int32 Again = 0; ; ++Again)
    {
        ++Rays;
        if (!GetWorld()->LineTraceSingleByObjectType(Hit, A, B, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
        {
            if (!Wall.bBlind) return EHit::Air;
            Met = {0.f, Wall.House.Get()};
            return EHit::Wall;
        }
        UPrimitiveComponent* const Its = Hit.GetComponent();
        // Fences that nobody sees are looked through.
        if (Its && Its != Wall.House.Get() && Again < 3 && Unseen.Num() < 64 && !IsSeen(*Its)) { Unseen.Add(Its); Params.AddIgnoredComponent(Its); continue; }
        break;
    }
    Met.Out = From - FMath::Sign(From - To) * Hit.Distance;
    if (Hit.bStartPenetrating || FMath::Abs(Hit.ImpactNormal | Wall.At.GetUnitAxis(EAxis::X)) < .985) return EHit::Other;
    Met.Its = Hit.GetComponent();
    return Met.Its && Met.Its == Wall.Of.Get() ? EHit::Wall : EHit::Other;
}

bool UPalmWalls::Survey(FWall& Wall)
{
    const UWorld& World = *GetWorld();
    if (!Wall.bGarden)
    {
        // Of a house only what can be seen from a road.
        double Away = 1.e9;
        for (const double Part : {.08, .5, .92})
        {
            double Its = 1.e9;
            const FVector At = Wall.At.TransformPosition(FVector(150., -Wall.On.Long * Part, 0.));
            PalmBeachTraffic::OnCarriageway(At.X, At.Y, &Its);
            Away = FMath::Min(Away, Its);
        }
        if (Away > OffRoad) return false;
    }
    const FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmWallsGround), true);
    // The ground before it: the lowest of some places, for a planter may stand at one of them.
    double Ground = 1.e9;
    int32 Found = 0;
    for (const double Part : {.06, .3, .5, .7, .94})
    {
        FHitResult Hit;
        const FVector From = Wall.At.TransformPosition(FVector(Wall.bGarden ? 45. : 65., -Wall.On.Long * Part, 170.));
        ++Rays;
        if (!World.LineTraceSingleByObjectType(Hit, From, From - FVector(0., 0., 460.), FCollisionObjectQueryParams(ECC_WorldStatic), Params) || Hit.bStartPenetrating) continue;
        Ground = FMath::Min(Ground, Hit.ImpactPoint.Z);
        ++Found;
    }
    if (Found == 0) return false;
    const FVector Was = Wall.At.GetLocation();
    const float Up = float(Ground - 1. - Was.Z);
    Wall.At.SetLocation(FVector(Was.X, Was.Y, Ground - 1.));
    if (Wall.bGarden) Wall.On.High -= Up;
    for (TArray<FPalmWallBox>* const All : {&Wall.On.Not, &Wall.On.Sills}) for (FPalmWallBox& Box : *All) { Box.U0 -= Up; Box.U1 -= Up; }
    if (Wall.On.High < 90.f) return false;

    // Its plane: what most of some rays agree on, be it the house or what stands before it now.
    TArray<FDepth> Depths;
    for (const float U : {.3f, .55f, .8f}) for (int32 K = 0; K < 9; ++K)
    {
        FDepth Met;
        Ask(Wall, Wall.On.Long * (K + .5f) / 9.f, FMath::Min(Wall.On.High, 280.f) * U, Before, -40.f, Met);
        if (Met.Its && (!Wall.bGarden || Met.Its == Wall.House.Get())) Depths.Add(Met);
    }
    const FDepth* Common = nullptr;
    int32 Most = 0;
    for (const FDepth& D : Depths)
    {
        int32 Same = 0;
        for (const FDepth& E : Depths) Same += E.Its == D.Its && FMath::Abs(D.Out - E.Out) < .6f ? 1 : 0;
        if (Same > Most) { Most = Same; Common = &D; }
    }
    if (Most < 2 && !Wall.bGarden) return false;
    if (Most < 2)
    {
        // Its upper tenth is the cap.
        Wall.bBlind = true;
        Wall.On.High *= .92f;
    }
    Wall.Plane = Most < 2 ? 0.f : Common->Out;
    if (Most >= 2 && Common->Its != Wall.House.Get())
    {
        // A ground floor of its own, with broad frames round its windows and a base.
        Wall.Of = Common->Its;
        for (FPalmWallBox& Box : Wall.On.Not) Box = {Box.R0 - 10.f, Box.U0 - 8.f, Box.R1 + 10.f, Box.U1 + 10.f};
        for (FPalmWallBox& Box : Wall.On.Sills) Box.U0 -= 8.f;
        Wall.On.Step = 24.f;
        Wall.On.Floor = 395.f;
    }

    // How much room there is before it. What only looks at the back of the garden wall is seen by nobody.
    float Room = 0.f;
    for (const float Part : {.25f, .5f, .75f})
    {
        FHitResult Hit;
        const FVector From = Wall.At.TransformPosition(FVector(Wall.Plane + 50., -Wall.On.Long * Part, 130.)), To = Wall.At.TransformPosition(FVector(Wall.Plane + 1600., -Wall.On.Long * Part, 130.));
        ++Rays;
        const bool bHit = World.LineTraceSingleByObjectType(Hit, From, To, FCollisionObjectQueryParams(ECC_WorldStatic), Params);
        if (bHit && !Wall.bGarden && Garden.IsValid() && Hit.GetComponent() && Hit.GetComponent()->GetOwner() == Garden->GetOwner()) continue;
        Room = FMath::Max(Room, bHit ? Hit.bStartPenetrating ? 0.f : Hit.Distance + 50.f : 1600.f);
    }
    if (Room < 170.f) return false;
    if (!Wall.bGarden && Room < 1000.f)
    {
        // An alley: hardly a bill, but whoever has a can goes there.
        Wall.On.Paint *= 2.f;
        Wall.On.Dirt = 1.25f;
    }
    // Up to where it is even; on top of a garden wall lies a narrower cap.
    if (Wall.bGarden)
        for (FDepth Met; Wall.On.High > 90.f; Wall.On.High -= 3.f)
        {
            if (Ask(Wall, Wall.On.Long * .31f, Wall.On.High, Before, Wall.Plane - 12.f, Met) == EHit::Wall && FMath::Abs(Met.Out - Wall.Plane) < .8f) break;
            if (Ask(Wall, Wall.On.Long * .73f, Wall.On.High, Before, Wall.Plane - 12.f, Met) == EHit::Wall && FMath::Abs(Met.Out - Wall.Plane) < .8f) break;
        }
    return Wall.On.High > 90.f;
}

void UPalmWalls::Upstairs(FWall& Wall)
{
    // The old wall goes on up there, behind the new ground floor if there is one; balconies, blinds and pipes may be before it.
    TArray<FPalmWallBox>& Sills = Wall.On.Sills;
    TArray<FDepth> Depths;
    TArray<int32> Whose;
    const TWeakObjectPtr<UPrimitiveComponent> Below = Wall.Of;
    Wall.Of = Wall.House;
    for (int32 I = 0; I < Sills.Num(); ++I)
    {
        const FPalmWallBox& Sill = Sills[I];
        if (Sill.U0 < Wall.On.High - 20.f) continue;
        const float Side = FMath::Min(14.f, (Sill.R1 - Sill.R0) * .3f);
        for (const FVector2f& P : {FVector2f(Sill.R0 + Side, Sill.U0 - 10.f), FVector2f(Sill.R1 - Side, Sill.U0 - 10.f), FVector2f((Sill.R0 + Sill.R1) * .5f, Sill.U0 - 60.f)})
        {
            FDepth Met;
            if (Ask(Wall, P.X, P.Y, Before, -40.f, Met) != EHit::Wall) continue;
            Depths.Add(Met);
            Whose.Add(I);
        }
    }
    Wall.Of = Below;
    float Plane = 0.f;
    int32 Most = 0;
    for (const FDepth& D : Depths)
    {
        int32 Same = 0;
        for (const FDepth& E : Depths) Same += FMath::Abs(D.Out - E.Out) < .6f ? 1 : 0;
        if (Same > Most) { Most = Same; Plane = D.Out; }
    }
    TArray<int32> Good;
    Good.SetNumZeroed(Sills.Num());
    for (int32 K = 0; K < Depths.Num(); ++K) Good[Whose[K]] += FMath::Abs(Depths[K].Out - Plane) < .6f ? 1 : 0;
    for (int32 I = Sills.Num() - 1; I >= 0; --I) if (Sills[I].U0 >= Wall.On.High - 20.f && Good[I] < 3) Sills.RemoveAt(I);
    if (Wall.On.Floor > 0.f) Wall.On.Over = Plane - Wall.Plane;
}

bool UPalmWalls::Look(FWall& Wall, double Until)
{
    if (Wall.Asked == INDEX_NONE)
    {
        Wall.As = Wall.On;
        Wall.Stood = Wall.At.GetLocation();
        Wall.Of = Wall.House;
        Shops(Wall);
        if (!Wall.Of.IsValid() || !Survey(Wall)) { Wall.Is = FWall::Bare; return true; }
        Wall.Asked = 0;
    }
    const int32 Across = FMath::Max(1, FMath::CeilToInt32(Wall.On.Long / Grid)), Lines = FMath::Max(3, FMath::CeilToInt32((Wall.On.High - 26.f) / (Wall.bGarden ? Grid : Grid * 1.4f)) + 1), Many = Across * Lines;
    const float Wide = Wall.On.Long / Across, Tall = (Wall.On.High - 26.f) / (Lines - 1);
    const auto IsFree = [&](float R, float U, bool& bAir)
    {
        FDepth Met;
        const EHit Hit = Ask(Wall, R, U, Wall.Plane + Before, Wall.Plane - 14.f, Met);
        bAir = Hit == EHit::Air;
        return Hit == EHit::Wall && FMath::Abs(Met.Out - Wall.Plane) < .8f;
    };
    if (Wall.Asked < Many)
    {
        if (Wall.Cells.Num() != Many) Wall.Cells.Init(0, Many);
        for (int32 Nth = 1; Wall.Asked < Many; ++Nth)
        {
            if ((Nth & 15) == 0 && FPlatformTime::Seconds() > Until) return false;
            const int32 I = Wall.Asked++;
            const float R = (I % Across + .5f) * Wide, U = 14.f + I / Across * Tall;
            if (Wall.On.Not.ContainsByPredicate([R, U](const FPalmWallBox& No) { return R > No.R0 && R < No.R1 && U > No.U0 && U < No.U1; })) { ++Wall.Shut; continue; }
            bool bAir = false;
            if (IsFree(R, U, bAir)) { ++Wall.Free; continue; }
            Wall.Cells[I] = 1;
            ++(bAir ? Wall.Air : Wall.Shut);
        }
        // Cells side by side that are taken become one place to keep clear of, and so do the same ones a line higher.
        for (int32 Line = 0; Line < Lines; ++Line)
            for (int32 X = 0; X < Across; ++X)
            {
                if (!Wall.Cells[Line * Across + X]) continue;
                const int32 From = X;
                while (X + 1 < Across && Wall.Cells[Line * Across + X + 1]) ++X;
                const FPalmWallBox Box{From * Wide, Line == 0 ? -5.f : 14.f + (Line - .5f) * Tall, (X + 1) * Wide, Line == Lines - 1 ? Wall.On.High + 5.f : 14.f + (Line + .5f) * Tall};
                FPalmWallBox* const Below = Wall.Taken.FindByPredicate([&Box](const FPalmWallBox& B) { return B.R0 == Box.R0 && B.R1 == Box.R1 && FMath::Abs(B.U1 - Box.U0) < 1.f; });
                if (Below) Below->U1 = Box.U1; else Wall.Taken.Add(Box);
            }
        Wall.Cells.Empty();
    }
    // Their edges lie somewhere between two rays: a few more tell where, or a bill would reach round a corner.
    for (int32 Nth = 0; Wall.Asked < Many + Wall.Taken.Num() * 2; ++Wall.Asked, ++Nth)
    {
        if (Nth > 0 && FPlatformTime::Seconds() > Until) return false;
        FPalmWallBox& Box = Wall.Taken[(Wall.Asked - Many) / 2];
        const bool bLeft = !((Wall.Asked - Many) & 1);
        float& Edge = bLeft ? Box.R0 : Box.R1;
        if (Edge < 1.f || Edge > Wall.On.Long - 1.f) continue;
        const float U = FMath::Clamp((Box.U0 + Box.U1) * .5f, 14.f, Wall.On.High - 12.f), Out = bLeft ? -Wide * .5f : Wide * .5f;
        float Good = Edge + Out, Bad = Edge - Out;
        for (int32 K = 0; K < 4; ++K) { const float Mid = (Good + Bad) * .5f; bool bAir = false; (IsFree(Mid, U, bAir) ? Good : Bad) = Mid; }
        Edge = Good;
    }
    Wall.On.Not.Append(Wall.Taken);
    Wall.Taken.Empty();
    // A wall that is hidden for the most part is not worth a mesh.
    if (Wall.Free * 12 < Wall.Free + Wall.Shut + Wall.Air || Wall.Free < 8) Wall.Is = FWall::Bare;
    else if (!Wall.bGarden) Upstairs(Wall);
    return true;
}

void UPalmWalls::Plan(FWall& Wall)
{
    const FVector At = Wall.At.GetLocation();
    Wall.On.Seed = int32((uint32(FMath::RoundToInt32(At.X * .05)) * 73856093u ^ uint32(FMath::RoundToInt32(At.Y * .05)) * 19349663u ^ uint32(FMath::RoundToInt32(Wall.At.Rotator().Yaw)) * 83492791u) & 0x3fffffffu);
    Wall.Made = MakeShared<FMade, ESPMode::ThreadSafe>();
    Wall.Is = FWall::Plans;
    // The houses are drawn a little coarser from afar.
    const float Off = Wall.Plane + (Wall.bGarden ? .45f : 1.4f);
    Wall.Work = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Into = Wall.Made, On = Wall.On, Off, bApart = !bOnWall]()
    {
        const FPalmWallPlan Is = FPalmWallPlan::Of(On);
        Into->Faults = Is.Faults(On);
        Into->Bills = Is.Bills + Is.Flyers;
        Into->Paints = Is.Pieces + Is.Tags;
        Into->Rest = Is.Patches + Is.Drips + Is.Ghosts + Is.Feet;
        Into->Skipped = Is.Left;
        Into->Sheets = Is.Sheets;
        Into->Sheets.Append(Is.Paints);
        FPalmModel Flat, Loose;
        Cast(Flat, Is.Flat, Off, FPalmModel::Solid, bApart);
        Cast(Loose, Is.Loose, Off, FPalmModel::Cut, false);
        Cast(Loose, Is.Backs, Off, FPalmModel::Cut, false);
        Into->Flat = FPalmCast::Of(Flat);
        Into->Loose = FPalmCast::Of(Loose);
    }, UE::Tasks::ETaskPriority::BackgroundNormal);
}

UStaticMeshComponent* UPalmWalls::Put(UStaticMesh* Mesh, const FTransform& At, float Far) const
{
    if (!Mesh || !IsValid(Holder)) return nullptr;
    UStaticMeshComponent* const Part = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
    Holder->AddInstanceComponent(Part);
    Part->SetMobility(EComponentMobility::Movable);
    Part->SetStaticMesh(Mesh);
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetGenerateOverlapEvents(false);
    Part->SetCanEverAffectNavigation(false);
    Part->SetCastShadow(false);
    Part->SetReceivesDecals(false);
    Part->SetVisibleInRayTracing(false);
    Part->bAffectDistanceFieldLighting = false;
    Part->bAffectDynamicIndirectLighting = false;
    Part->SetTranslucentSortPriority(4);
    Part->SetupAttachment(Holder->GetRootComponent());
    Part->SetRelativeTransform(At);
    Part->SetCullDistance(Far);
    Part->RegisterComponent();
    return Part;
}

void UPalmWalls::Taste()
{
    const APlayerController* const PC = Black.bNow ? GetWorld()->GetFirstPlayerController() : nullptr;
    if (!PC || !PC->PlayerCameraManager)
    {
        if (Crumb.IsValid()) Crumb->DestroyComponent();
        Crumb.Reset();
        return;
    }
    const FRotator Way = PC->PlayerCameraManager->GetCameraRotation();
    const FTransform At(FRotator(0., Way.Yaw + 180., 0.), PC->PlayerCameraManager->GetCameraLocation() + Way.Vector() * 120.);
    if (Crumb.IsValid()) { Crumb->SetRelativeTransform(At); return; }
    FPalmModel Model;
    for (const int32 Slot : {int32(FPalmModel::Solid), int32(FPalmModel::Cut)})
    {
        const double R = Slot * 3.;
        Model.Quad(FVector(R, 1., 0.), FVector(R + 1., 1., 0.), FVector(R + 1., 0., 0.), FVector(R, 0., 0.), FVector2f(.05f, .05f), FVector2f(.06f, .06f), Slot);
    }
    Crumb = Put(FPalmCast::Of(Model).Mesh(Holder, {Paints[0].Get(), Paints[1].Get()}), At, 100000.f);
}

void UPalmWalls::Hang(FWall& Wall)
{
    const double From = FPlatformTime::Seconds();
    FMade& Made = *Wall.Made;
    Wall.Flat = Put(Made.Flat.Mesh(Holder, {bOnWall ? Paints[0].Get() : Paints[1].Get()}), Wall.At, Wall.bGarden ? 18000.f : 12000.f);
    if (Paints[1]) Wall.Loose = Put(Made.Loose.Mesh(Holder, {nullptr, Paints[1].Get()}), Wall.At, 3500.f);
    Wall.Tris = Made.Flat.Tris + Made.Loose.Tris;
    Wall.Bills = Made.Bills;
    Wall.Paints = Made.Paints;
    Wall.Rest = Made.Rest;
    Wall.Skipped = Made.Skipped;
    Wall.Faults = Made.Faults;
    Wall.Sheets = MoveTemp(Made.Sheets);
    Wall.Made.Reset();
    Wall.Work = UE::Tasks::FTask();
    Wall.Is = FWall::Hung;
    Slowest = FMath::Max(Slowest, FPlatformTime::Seconds() - From);
    PalmCity::Did(TEXT("wall bills"));
}

int32 UPalmWalls::Nearest(const FVector& Eye, bool bFar) const
{
    // The garden walls are few and long: all of them while there is time for it.
    int32 Best = INDEX_NONE;
    double Least = 1.e30;
    for (int32 I = 0; I < Walls.Num(); ++I)
    {
        const FWall& Wall = Walls[I];
        if (Wall.Is != FWall::Fresh) continue;
        // To the nearest place on it.
        const FVector Its = Wall.At.InverseTransformPosition(Eye);
        const double Off = FMath::Square(Its.X) + FMath::Square(FMath::Max(0., FMath::Max(Its.Y, -Its.Y - Wall.On.Long)));
        if (Off < Least && (Wall.bGarden || bStand) && (Off < Reach * Reach || (bFar && Wall.bGarden))) { Least = Off; Best = I; }
    }
    return Best;
}

void UPalmWalls::Report()
{
    // A street is all the walls in one line.
    struct FStreet { FName Name; int32 Walls = 0, Bills = 0, Paints = 0, Rest = 0, Skipped = 0, Bare = 0, Shut = 0; double Metres = 0.; };
    TArray<FStreet> Streets;
    FIntVector Faults = FIntVector::ZeroValue;
    FStreet Sum;
    int32 Tris = 0, Fresh = 0, Blind = 0;
    for (const FWall& Wall : Walls)
    {
        if (Wall.Is == FWall::Fresh) { ++Fresh; continue; }
        Blind += Wall.bBlind ? 1 : 0;
        const FVector At = Wall.At.GetLocation(), Out = Wall.At.GetUnitAxis(EAxis::X);
        const bool bX = FMath::Abs(Out.X) > .7;
        const FName Name(*FString::Printf(TEXT("%s_%s%d"), Wall.bGarden ? TEXT("garden") : TEXT("house"), bX ? TEXT("x") : TEXT("y"), FMath::RoundToInt32((bX ? At.X : At.Y) / 1000.)));
        FStreet* Street = Streets.FindByPredicate([Name](const FStreet& S) { return S.Name == Name; });
        if (!Street) { Street = &Streets.AddDefaulted_GetRef(); Street->Name = Name; }
        for (FStreet* const To : {Street, &Sum})
        {
            To->Shut += Wall.Shut + Wall.Air;
            if (Wall.Is == FWall::Bare) { ++To->Bare; continue; }
            ++To->Walls; To->Bills += Wall.Bills; To->Paints += Wall.Paints; To->Rest += Wall.Rest; To->Skipped += Wall.Skipped; To->Metres += Wall.On.Long * .01;
        }
        Faults += Wall.Faults;
        Tris += Wall.Tris;
    }
    Streets.Sort([](const FStreet& A, const FStreet& B) { return A.Bills + A.Paints > B.Bills + B.Paints; });
    for (int32 I = 0; I < FMath::Min(12, Streets.Num()); ++I)
    {
        const FStreet& S = Streets[I];
        if (S.Walls) UE_LOG(LogTemp, Display, TEXT("PALM_WALLS street=%s walls=%d metres=%.0f bills=%d graffiti=%d dirt=%d no_room=%d taken_cells=%d bare=%d"), *S.Name.ToString(), S.Walls, S.Metres, S.Bills, S.Paints, S.Rest, S.Skipped, S.Shut, S.Bare);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_WALLS done walls=%d metres=%.0f bills=%d graffiti=%d dirt=%d no_room=%d bare=%d blind=%d later=%d tris=%d rays=%d survey_ms=%.1f slowest_mesh_ms=%.2f too_deep=%d on_windows=%d past_the_end=%d"),
        Sum.Walls, Sum.Metres, Sum.Bills, Sum.Paints, Sum.Rest, Sum.Skipped, Sum.Bare, Blind, Fresh, Tris, Rays, Seconds * 1000., Slowest * 1000., Faults.X, Faults.Y, Faults.Z);
}

void UPalmWalls::Check()
{
    int32 Sheets = 0, Air = 0, Covered = 0, Gone = 0;
    FIntVector Faults = FIntVector::ZeroValue;
    for (const FWall& Wall : Walls)
    {
        if (Wall.Is != FWall::Hung) continue;
        Faults += Wall.Faults;
        if (!Wall.Of.IsValid() || !Wall.Of->IsVisible()) { Gone += Wall.Sheets.Num(); continue; }
        for (const FPalmWallBox& Box : Wall.Sheets)
        {
            ++Sheets;
            bool bAir = false, bCovered = false;
            for (const FVector2f& Part : {FVector2f(.5f, .5f), FVector2f(.06f, .06f), FVector2f(.94f, .06f), FVector2f(.06f, .94f), FVector2f(.94f, .94f)})
            {
                FDepth Met;
                const EHit Hit = Ask(Wall, FMath::Lerp(Box.R0, Box.R1, Part.X), FMath::Lerp(Box.U0, Box.U1, Part.Y), Wall.Plane + Before, Wall.Plane - 14.f, Met);
                bAir |= Hit == EHit::Air || Met.Out < Wall.Plane - 1.f;
                bCovered |= Hit == EHit::Other && Met.Out > Wall.Plane + 1.f;
            }
            Air += bAir ? 1 : 0;
            Covered += bCovered ? 1 : 0;
        }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_WALLS check sheets=%d too_deep=%d on_windows=%d past_the_end=%d in_the_air=%d behind_something=%d wall_gone=%d"), Sheets, Faults.X, Faults.Y, Faults.Z, Air, Covered, Gone);
}

void UPalmWalls::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!World || !World->HasBegunPlay() || bFailed || !PalmMap::Of(World).bLanes) return;
    const double Time = FPlatformTime::Seconds();
    if (!CVarWalls.GetValueOnGameThread())
    {
        // Out of sight at once; what it takes is given back when it stays off.
        if (Stage == EStage::Waits) return;
        if (!bHidden)
        {
            bHidden = true;
            OffAt = Time;
            if (IsValid(Holder)) Holder->SetActorHiddenInGame(true);
            UE_LOG(LogTemp, Display, TEXT("PALM_WALLS on=0"));
        }
        else if (Time - OffAt > 20.) Clear();
        return;
    }
    if (bHidden)
    {
        bHidden = false;
        if (IsValid(Holder)) Holder->SetActorHiddenInGame(false);
        UE_LOG(LogTemp, Display, TEXT("PALM_WALLS on=1"));
    }
    const bool bMay = Black.Look(World);
    if (Stage != EStage::Waits && !IsValid(Holder)) { Clear(); return; }
    switch (Stage)
    {
    case EStage::Waits:
        if (bMay && Start()) Stage = EStage::Paints;
        return;
    case EStage::Paints:
        if (Work.IsCompleted()) Stage = EStage::Dyes;
        return;
    case EStage::Dyes:
        if (!bMay || !Dye()) return;
        if (bFailed) { Clear(); return; }
        Stage = EStage::Hangs;
        return;
    default:
        break;
    }

    if (Time > SoakAt) { SoakAt = Time + .3; Soak(); }
    if (Black.bNow || Crumb.IsValid()) Taste();
    // The houses when the map has come in; the garden walls stand up when the picture opens.
    if (!bHouses && Black.bGround && bMay) { FindHouses(); return; }
    if (OpenAt <= 0. && !Black.bNow) OpenAt = Time;
    const bool bSoon = OpenAt <= 0. || Time - OpenAt < 45.;
    if (!bGarden && OpenAt > 0. && Time > GardenAt)
    {
        GardenAt = Time + (bSoon ? .4 : 3.);
        if (FindGarden()) { bGarden = true; RushTill = Time + 6.; }
        return;
    }
    Watch(Time);
    // What has been taken down takes its bills with it, and what is there instead is asked anew.
    if (Walls.Num())
    {
        Turn = (Turn + 1) % Walls.Num();
        FWall& Wall = Walls[Turn];
        if (Wall.Is == FWall::Hung && (!Wall.Of.IsValid() || !Wall.Of->IsVisible())) { Renew(Wall); StandAt = 0.; }
    }

    // In the first seconds after the black picture, and behind every later one, as fast as it goes; else hardly anything of a frame.
    const bool bRush = Time < RushTill || Black.bNow;
    const bool bLate = PalmCity::Now(World).Late > .2f;
    for (int32 I = Planned.Num() - 1; I >= 0; --I)
    {
        FWall& Wall = Walls[Planned[I]];
        if (!Wall.Work.IsCompleted() || (!bMay && !bRush)) continue;
        if (!bRush && Time < HangAt) break;
        Hang(Wall);
        Planned.RemoveAt(I);
        HangAt = Time + (bLate ? .35 : .18);
        break;
    }
    if (Planned.Num() >= 6) return;
    const APlayerController* const PC = World->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager) return;
    const double Until = Time + (Black.bNow ? .008 : bRush ? .0018 : bLate ? .00006 : .0001);
    // Before the garden walls have come there is no telling which houses are behind them.
    if (!bGarden && bSoon) return;
    if (Now == INDEX_NONE)
    {
        if (Time < SeekAt) return;
        Now = Nearest(PC->PlayerCameraManager->GetCameraLocation(), bRush);
        if (Now == INDEX_NONE)
        {
            SeekAt = Time + .5;
            int32 Hung = 0;
            for (const FWall& Wall : Walls) Hung += Wall.Is == FWall::Hung || Wall.Is == FWall::Bare ? 1 : 0;
            if (Planned.Num() == 0 && Hung != Seen && Time > TellAt) { Seen = Hung; TellAt = Time + 30.; Report(); }
            return;
        }
    }
    FWall& Wall = Walls[Now];
    const bool bDone = Look(Wall, Until);
    Seconds += FPlatformTime::Seconds() - Time;
    if (!bDone) return;
    if (Wall.Is != FWall::Bare) { Plan(Wall); Planned.Add(Now); }
    Now = INDEX_NONE;
}
