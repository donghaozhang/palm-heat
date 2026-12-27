#include "PalmFrontage.h"
#include "PalmBoardwalk.h"
#include "Engine/StaticMeshActor.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#include "PalmCityState.h"
#include "PalmFrontArt.h"
#include "PalmFrontRooms.h"
#include "PalmFrontStains.h"
#include "PalmMap.h"
#include "PalmMapBeachTraffic.h"
#include "PalmMapBeachWk.h"
#include "PalmPaper.h"
#include "PalmWestEnd.h"
// What is built above, where the program has it: the ground floor goes with the colour of the house.
#if __has_include("PalmRoofs.h")
#include "PalmRoofs.h"
#define PALM_FRONT_ROOFS 1
#else
#define PALM_FRONT_ROOFS 0
#endif
#include "Async/ParallelFor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PixelFormat.h"
#include "TextureResource.h"
#include <atomic>
#if __has_include("PalmWallBusy.h")
#include "PalmWallBusy.h"
#define PALM_TELLS_WALLS 1
#else
#define PALM_TELLS_WALLS 0
#endif

namespace
{
TAutoConsoleVariable<int32> CVarFrontage(TEXT("palm.Frontage"), 1,
    TEXT("1 = the houses behind the hotels have ground floors with deep windows, doors on steps, signs, awnings and pipes. 0 = the painted walls of the map."));
TAutoConsoleVariable<float> CVarFrontBright(TEXT("palm.Frontage.Glow"), 1.f, TEXT("How bright their rooms, signs and lamps are, times this."));
TAutoConsoleVariable<int32> CVarFrontRooms(TEXT("palm.Frontage.Rooms"), 1, TEXT("1 = furnished rooms with lamps, shadows and a middle behind their glass. 0 = painted walls behind it, as before."));
TAutoConsoleVariable<float> CVarFrontBreeze(TEXT("palm.Frontage.Breeze"), 1.f, TEXT("How far the wind lifts the hems of the awnings, theirs and those of the small shops, 0 to 2; it blows harder when it rains. 0 = they hang still."));
TAutoConsoleVariable<float> CVarFrontSoil(TEXT("palm.Frontage.Soil"), 1.f, TEXT("How much of what rain, rust and the street have left on them one sees, 0 to 1. 0 = as if they had been painted this morning."));
TAutoConsoleVariable<int32> CVarFrontLights(TEXT("palm.Frontage.Lights"), 2, TEXT("How many of the nearest of their lamps light the wall and the pavement with a real light, without shadows, 0 to 4."));

struct FFrontRow { const TCHAR* Mesh; float X, Y, Z, Yaw, Wide, High; int32 Kind; };
const FFrontRow FrontRows[] = {
#define PALM_FAR_WINDOW(Mesh, X, Y, Z, Yaw, Wide, High, Kind) {TEXT(Mesh), X, Y, Z, Yaw, Wide, High, Kind},
#include "PalmMapBeach_Far.inl"
    {nullptr, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0}};
const TCHAR* const FrontRooms[] = {
#define PALM_FAR_ROOM(Path) TEXT(Path),
#include "PalmMapBeach_Far.inl"
    nullptr};
constexpr int32 FrontRowCount = UE_ARRAY_COUNT(FrontRows) - 1, GlassNumbers = 7, RoomCopiesKept = 5;
constexpr EParallelForFlags FrontQuietly = EParallelForFlags::BackgroundPriority | EParallelForFlags::Unbalanced;
constexpr double FrontRowsBelow = 330.;         // what is painted lower than this belongs to the ground floor
constexpr double FrontShopHalf = 312.;           // of a small shop, with the frame of its front
constexpr double FrontOnStreet = 1000., FrontNearStreet = 2400.;      // how far a wall is from the kerb that gets a floor of its own, and one of which only the windows are built

/** From 0 to 1, the same in every game. */
float FrontRoll(uint32 Seed, uint32 Salt) { return ((HashCombine(Seed, Salt * 7919u + 13u) * 2654435761u) >> 8) / float(1 << 24); }

/** 0 by day, 1 when it is night enough for lamps. */
float FrontNight(const UWorld* World) { return UPalmMapStage::DayRaised(World) ? 0.f : FMath::GetMappedRangeValueClamped(FVector2f(.15f, .6f), FVector2f(0.f, 1.f), PalmCity::Dark(World)); }

/** Numbers, not colours: what is in it is read as it is. */
UTexture2D* FrontSheet(FIntPoint Size, TConstArrayView<TArray<FColor>> Copies)
{
    UTexture2D* const Made = Copies.Num() && Copies[0].Num() == Size.X * Size.Y ? UTexture2D::CreateTransient(Size.X, Size.Y, PF_B8G8R8A8) : nullptr;
    if (!Made || !Made->GetPlatformData() || Made->GetPlatformData()->Mips.Num() < 1) return nullptr;
    Made->SRGB = false;
    Made->NeverStream = true;
    Made->Filter = TextureFilter::TF_Default;
    Made->AddressX = Made->AddressY = TextureAddress::TA_Clamp;
    for (int32 M = 0; M < Copies.Num(); ++M)
    {
        if (M > 0) Made->GetPlatformData()->Mips.Add(new FTexture2DMipMap(FMath::Max(1, Size.X >> M), FMath::Max(1, Size.Y >> M), 1));
        FTexture2DMipMap& Mip = Made->GetPlatformData()->Mips[M];
        const int64 Bytes = int64(Copies[M].Num()) * sizeof(FColor);
        void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
        if (M > 0) Data = Mip.BulkData.Realloc(Bytes);
        FMemory::Memcpy(Data, Copies[M].GetData(), Bytes);
        Mip.BulkData.Unlock();
    }
    Made->UpdateResource();
    return Made;
}

UTextureCube* FrontCube(TConstArrayView<TArray<FColor>> Copies)
{
    constexpr int32 Wide = PalmFrontArt::RoomWide;
    UTextureCube* const Made = Copies.Num() == RoomCopiesKept ? UTextureCube::CreateTransient(Wide, Wide, PF_B8G8R8A8) : nullptr;
    if (!Made || !Made->GetPlatformData() || Made->GetPlatformData()->Mips.Num() < 1) return nullptr;
    Made->SRGB = true;
    Made->NeverStream = true;
    Made->Filter = TextureFilter::TF_Trilinear;
    for (int32 M = 0; M < RoomCopiesKept; ++M)
    {
        if (M > 0) Made->GetPlatformData()->Mips.Add(new FTexture2DMipMap(Wide >> M, Wide >> M, 1));
        FTexture2DMipMap& Mip = Made->GetPlatformData()->Mips[M];
        const int64 Bytes = int64(Copies[M].Num()) * sizeof(FColor);
        void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
        if (M > 0) Data = Mip.BulkData.Realloc(Bytes);
        FMemory::Memcpy(Data, Copies[M].GetData(), Bytes);
        Mip.BulkData.Unlock();
    }
    Made->UpdateResource();
    return Made;
}

/** The furnished rooms are kept in one file: what it is, for which rooms, and then one copy after the other. */
constexpr uint32 FrontSuiteIs = 0x534D5250u;
constexpr int32 FrontSuiteHead = 3 * sizeof(uint32);
FIntPoint FrontSuiteSize(int32 Copy) { return FIntPoint(PalmFrontRooms::RowWide >> Copy, (PalmFrontRooms::Tall >> Copy) * PalmFrontRooms::Rooms); }
int32 FrontSuiteBytes(int32 Copy) { return FrontSuiteSize(Copy).X * FrontSuiteSize(Copy).Y; }      // a byte a point
int32 FrontSuiteStart(int32 Copy) { int32 At = FrontSuiteHead; for (int32 M = 0; M < Copy; ++M) At += FrontSuiteBytes(M); return At; }

UTexture2D* FrontSuite(const TArray<uint8>& Bytes)
{
    const FIntPoint Size = FrontSuiteSize(0);
    UTexture2D* const Made = Bytes.Num() == FrontSuiteStart(PalmFrontRooms::Copies) ? UTexture2D::CreateTransient(Size.X, Size.Y, PF_DXT5) : nullptr;
    if (!Made || !Made->GetPlatformData() || Made->GetPlatformData()->Mips.Num() < 1) return nullptr;
    Made->SRGB = true;
    Made->NeverStream = true;
    Made->Filter = TextureFilter::TF_Default;
    Made->AddressX = Made->AddressY = TextureAddress::TA_Clamp;
    for (int32 M = 0; M < PalmFrontRooms::Copies; ++M)
    {
        if (M > 0) Made->GetPlatformData()->Mips.Add(new FTexture2DMipMap(FrontSuiteSize(M).X, FrontSuiteSize(M).Y, 1));
        FTexture2DMipMap& Mip = Made->GetPlatformData()->Mips[M];
        void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
        if (M > 0) Data = Mip.BulkData.Realloc(FrontSuiteBytes(M));
        FMemory::Memcpy(Data, &Bytes[FrontSuiteStart(M)], FrontSuiteBytes(M));
        Mip.BulkData.Unlock();
    }
    Made->UpdateResource();
    return Made;
}

/** The painted rooms are fewer: which of them comes nearest to one of the others. */
int32 FrontPainted(int32 Room) { return Room < PalmFrontArt::Rooms ? Room : Room == 12 ? 8 : Room == 13 ? 11 : Room == 14 ? 9 : 10; }

/** What colour the walls above are to have, as one sees them. False while they are as the map has them. */
bool FrontColourAbove(const UWorld& World, const UStaticMeshComponent* House, FLinearColor& Seen)
{
#if PALM_FRONT_ROOFS
    const UPalmRoofs* const Roofs = World.GetSubsystem<UPalmRoofs>();
    return Roofs && House && Roofs->WallOf(House, Seen);
#else
    return false;
#endif
}
/** That is known by now, or there will be none. */
bool FrontColoursKnown(const UWorld& World)
{
#if PALM_FRONT_ROOFS
    const UPalmRoofs* const Roofs = World.GetSubsystem<UPalmRoofs>();
    return !Roofs || Roofs->IsDecided();
#else
    return true;
#endif
}

void FrontJoin(FPalmModel& Into, const FPalmModel& From, const FTransform& By)
{
    Into.Faces.Reserve(Into.Faces.Num() + From.Faces.Num());
    for (FPalmFace Face : From.Faces)
    {
        for (FVector3f& P : Face.P) P = FVector3f(By.TransformPosition(FVector(P)));
        Into.Faces.Add(Face);
    }
}
}

struct UPalmFrontage::FStock
{
    FPalmLetters Letters;
    TArray<TArray<FColor>> Colour, Bumps, Shine, Boards, Rooms, Soil;     // whole and in smaller copies
    TArray<TArray<FColor>> Cubes[PalmFrontArt::Rooms];              // the rooms for the glass of the map
    struct FPart { FTransform At; FPalmCast Far, Near, Cards, Dirt, Flaps; TArray<FBox> Bodies, Screwed; };
    TArray<FPart> Parts;                                            // by house
    struct FGlass { FTransform At; PalmFrontShapes::FPane Is; };
    TArray<FGlass> Glass;
    TArray<PalmFrontShapes::FLamp> Lamps;
    TArray<PalmFrontShapes::FEdge> Rims;
    FPalmCast Pane;
    int32 Windows = 0, Doors = 0, Signs = 0, Awnings = 0, Tris = 0;
    double Painted = 0., Shaped = 0.;
};

struct UPalmFrontage::FSuite
{
    TArray<uint8> Bytes;            // as they are kept
    double Took = 0.;
    bool bKept = false;             // they had been made before
    std::atomic<bool> bStop{false};
};

bool UPalmFrontage::IsSettled() const
{
    return !CVarFrontage.GetValueOnGameThread() || Stage == EStage::Stands || Stage == EStage::Nothing;
}

void UPalmFrontage::Deinitialize()
{
    Holder = nullptr;       // it goes with the world, and so do they
    if (Suite) Suite->bStop = true;
    Clear();
    Super::Deinitialize();
}

void UPalmFrontage::Clear()
{
#if PALM_TELLS_WALLS
    FPalmWallBusy::Forget(GetWorld());
#endif
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    Kept.Reset();
    Skins.Reset();
    Panes.Reset();
    Stock.Reset();          // the background keeps its own hold on it
    Painting = Shaping = UE::Tasks::FTask();
    Kinds.Reset();
    Houses.Reset();
    WalkFound = 0;
    Plans.Reset();
    Cards.Reset();
    Soiled.Reset();
    Soil = Hem = nullptr;
    Lamps.Reset();
    Rims.Reset();
    Throws.Reset();
    Best.Reset();
    Stage = EStage::Waits;
    LevelNow = Next = Waited = Refused = Held = Decides = Matched = 0;
    NightShown = RainShown = SoilShown = -1.f;
    WetShown = 0.f;
    GustShown = -1.f;
    ChooseAt = Seconds = 0.;
}

bool UPalmFrontage::Start()
{
    if (Base.Num() == 0)
    {
        for (const TCHAR* const Path : {TEXT("/Game/PalmHeat/World/Materials/M_Palm_Solid.M_Palm_Solid"), TEXT("/Game/PalmHeat/World/Materials/M_Palm_Masked.M_Palm_Masked"), TEXT("/Game/PalmDetail/M_PalmPane.M_PalmPane"),
            TEXT("/Game/PalmHeat/BlastFx/Materials/M_PalmGlow.M_PalmGlow")}) Base.Add(LoadObject<UMaterialInterface>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
        // Better still is the glass that looks into rooms of their real size.
        Base.Add(GPixelFormats[PF_DXT5].Supported ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmDetail/M_PalmRoom.M_PalmRoom"), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr);
        for (const TCHAR* const Path : {TEXT("/Game/PalmDetail/M_PalmStain.M_PalmStain"), TEXT("/Game/PalmDetail/M_PalmAwning.M_PalmAwning")}) Base.Add(LoadObject<UMaterialInterface>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
        // Without the glass of our own the rooms are looked up as in the far windows: deep, but without a glint on the pane or anybody behind it.
        for (const TCHAR* const Path : FrontRooms) if (Path && !Base[2]) Base[2] = LoadObject<UMaterialInterface>(nullptr, Path);
    }
    bWanted = CVarFrontRooms.GetValueOnGameThread() != 0;
    bFurnished = bWanted && Base[4];
    bGlass = bFurnished || (Base[2] && Base[2]->GetFName() == TEXT("M_PalmPane"));
    if (bFurnished) Furnish();
    for (int32 I = 0; I < FrontRowCount; ++I)
    {
        const FName Name(FrontRows[I].Mesh);
        if (Kinds.Num() == 0 || Kinds.Last().Mesh != Name) Kinds.Add({Name, I, 0});
        ++Kinds.Last().Count;
    }
    Waited = 0;
    Holder = FrontRowCount > 0 && Base[0] && Base[1] && (Base[2] || bFurnished) ? PalmTinyHolder(*GetWorld()) : nullptr;
    Stock = MakeShared<FStock, ESPMode::ThreadSafe>();
    FPalmLetters& Letters = Stock->Letters;
    Letters.Wide = 512;
    Letters.High = 64;
    for (const TCHAR* const Each : PalmFrontArt::Words()) Letters.Words.Add(Each);
    PalmCity::Did(TEXT("front words"));
    if (!Holder || !FPalmPaper::Letters(*GetWorld(), PalmFrontArt::Words(), FIntPoint(Letters.Wide, Letters.High), Letters.Ink))
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_FRONTAGE nothing rows=%d solid=%d cut=%d room=%d holder=%d, the painted walls stay"), FrontRowCount, Base[0] ? 1 : 0, Base[1] ? 1 : 0, Base[2] ? 1 : 0, Holder ? 1 : 0);
        Clear();
        Stage = EStage::Nothing;
        return false;
    }
    Painting = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Into = Stock, bCubes = !bGlass, bRooms = !bFurnished, bSoil = Base[5] != nullptr]()
    {
        const double From = FPlatformTime::Seconds();
        Into->Letters.Measure();
        PalmFrontArt::FSheets Sheets;
        PalmFrontArt::Paint(Sheets, Into->Letters);
        constexpr int32 Wide = PalmFrontArt::RoomWide;
        FPalmPicture All;
        if (bRooms && !bCubes) All.Start(Wide * 5, Wide * PalmFrontArt::Rooms, FColor(0, 0, 0, 255));
        ParallelFor(bRooms ? PalmFrontArt::Rooms : 0, [&Into, &All, bCubes](int32 Room)
        {
            TArray<FPalmPicture> Walls, Faces;
            PalmFrontArt::Room(Room, Walls);
            if (!bCubes)
            {
                for (int32 W = 0; W < Walls.Num(); ++W)
                    for (int32 Y = 0; Y < Wide; ++Y) FMemory::Memcpy(&All.Px[(Room * Wide + Y) * All.Wide + W * Wide], &Walls[W].Px[Y * Wide], Wide * sizeof(FColor));
                return;
            }
            PalmFrontArt::Cube(Walls, Faces);
            Into->Cubes[Room].SetNum(RoomCopiesKept);
            for (const FPalmPicture& Face : Faces)
            {
                const TArray<TArray<FColor>> Copies = Face.Copies();
                for (int32 M = 0; M < RoomCopiesKept; ++M) Into->Cubes[Room][M].Append(Copies[M]);
            }
        }, FrontQuietly);
        FPalmPicture Stains;
        if (bSoil) PalmFrontStains::Paint(Stains);
        const FPalmPicture* const Whole[] = {&Sheets.Colour, &Sheets.Bumps, &Sheets.Shine, &Sheets.Boards, &All, &Stains};
        TArray<TArray<FColor>>* const To[] = {&Into->Colour, &Into->Bumps, &Into->Shine, &Into->Boards, &Into->Rooms, &Into->Soil};
        ParallelFor(UE_ARRAY_COUNT(To), [&Whole, &To](int32 K) { if (Whole[K]->Px.Num()) *To[K] = Whole[K]->Copies(); }, FrontQuietly);
        // Fewer copies than there could be: in the smaller ones the rooms would run into one another.
        if (!bCubes) Into->Rooms.SetNum(FMath::Min(Into->Rooms.Num(), RoomCopiesKept));
        Into->Painted = FPlatformTime::Seconds() - From;
    });
    return true;
}

bool UPalmFrontage::Look()
{
    const TArray<ULevel*>& All = GetWorld()->GetLevels();
    TInlineComponentArray<UStaticMeshComponent*> Parts;
    for (int32 Left = 2500; Left > 0 && LevelNow < All.Num(); --Left)
    {
        const ULevel* const Level = All[LevelNow];
        if (!Level || Next >= Level->Actors.Num()) { ++LevelNow; Next = 0; continue; }
        const AActor* const Actor = Level->Actors[Next++];
        if (!IsValid(Actor) || Actor->IsHidden()) continue;
        Parts.Reset();
        Actor->GetComponents(Parts);
        for (UStaticMeshComponent* const Part : Parts)
        {
            const UStaticMesh* const Mesh = Part && Part->IsVisible() && !Part->IsA<UInstancedStaticMeshComponent>() ? Part->GetStaticMesh() : nullptr;
            if (!Mesh) continue;
            // The coastal hotels are made of separate wall panels. Match
            // their built-in returns during the existing one-off walk. Avoid
            // binding to map package names, generated trims or moving cars.
            const FVector Centre = Part->Bounds.Origin;
            if (Centre.X < -1070. && Centre.X > -1980. && Centre.Z < 530. &&
                Centre.Y > 2400. && Centre.Y < 38600. && Actor->IsA<AStaticMeshActor>())
            {
                const FVector E = Part->Bounds.BoxExtent;
                static_assert(PalmBoardwalk::Count <= 32);
                if (E.X < 118. && E.Y > 37. && E.Z > 34.)
                for (int32 K = 0; K < PalmBoardwalk::Count; ++K)
                {
                    if (WalkFound & (1u << K)) continue;
                    const auto& Spot = PalmBoardwalk::Row[K];
                    const double Gap = Spot.X - Centre.X - E.X;
                    if (Gap >= 2. && Gap <= 54. && FMath::Abs(Centre.Y - Spot.Y) < Spot.Width * .5 &&
                        Centre.Z - E.Z <= Spot.Z + 338 && Centre.Z + E.Z >= Spot.Z + 315)
                        WalkFound |= (1u << K);
                }
            }
            if (Mesh->GetBounds().BoxExtent.Z < 350.) continue;
            if (const FKind* const Kind = Kinds.FindByPredicate([Name = Mesh->GetFName()](const FKind& Each) { return Each.Mesh == Name; })) Houses.Add({Part->GetComponentTransform(), Part, Kind->First, Kind->Count});
        }
    }
    return LevelNow >= All.Num();
}

void UPalmFrontage::Ask(const FHouse& House)
{
    struct FSeen { FVector At, Out; double Wide, High; int32 Kind; bool bDone; };
    UWorld& World = *GetWorld();
    TArray<FSeen> All;
    const FVector Size = House.At.GetScale3D().GetAbs(), Foot = House.At.GetLocation();
    for (int32 I = House.First; I < House.First + House.Count; ++I)
    {
        const FFrontRow& Row = FrontRows[I];
        if (Row.Z >= FrontRowsBelow) continue;
        const FVector Looks = FRotator(0., Row.Yaw, 0.).Vector();
        All.Add({House.At.TransformPosition(FVector(Row.X, Row.Y, Row.Z)), House.At.TransformVector(Looks).GetSafeNormal2D(), Row.Wide * (FMath::Abs(Looks.X) > .7 ? Size.Y : Size.X), Row.High * Size.Z, Row.Kind, false});
    }
    const UPalmWestEnd* const West = World.GetSubsystem<UPalmWestEnd>();
    const UStaticMeshComponent* const Body = House.Part.Get();
    const bool bBody = Body && Body->GetCollisionEnabled() != ECollisionEnabled::NoCollision;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmFrontage), true);
    const uint32 Seed = HashCombine(GetTypeHash(FMath::RoundToInt32(Foot.X / 100.)), GetTypeHash(FMath::RoundToInt32(Foot.Y / 100.)));
    for (int32 First = 0; First < All.Num(); ++First)
    {
        if (All[First].bDone) continue;
        // All that lies in one plane is one wall. Its corners are where the windows round them are.
        const FVector Out = All[First].Out, Right = Out ^ FVector::UpVector;
        const FVector From(All[First].At.X, All[First].At.Y, Foot.Z);
        const auto Along = [&](const FVector& At) { return (At - From) | Right; };
        double Low = 1.e9, High = -1.e9, Left = 1.e9, End = -1.e9;
        TArray<int32> Its;
        for (int32 I = First; I < All.Num(); ++I)
        {
            FSeen& Each = All[I];
            if (Each.bDone || (Each.Out | Out) < .99 || FMath::Abs((Each.At - From) | Out) > 30.) continue;
            Each.bDone = true;
            Its.Add(I);
            Low = FMath::Min(Low, Along(Each.At) - Each.Wide * .5);
            High = FMath::Max(High, Along(Each.At) + Each.Wide * .5);
        }
        for (const FSeen& Each : All)
            if (FMath::Abs(Each.Out | Out) < .1) { Left = FMath::Min(Left, Along(Each.At)); End = FMath::Max(End, Along(Each.At)); }
        Left = Left > Low - 12. ? Low - 45. : FMath::Max(Left, Low - 700.);
        End = End < High + 12. ? High + 45. : FMath::Min(End, High + 700.);

        double Off = 1.e9;
        const FVector Middle = From + Right * ((Left + End) * .5);
        PalmBeachTraffic::OnCarriageway(Middle.X + Out.X * 60., Middle.Y + Out.Y * 60., &Off);
        const bool bStreet = Off < FrontOnStreet;
        if (!bStreet)
            Its.RemoveAll([&](int32 I) { double Away = 1.e9; PalmBeachTraffic::OnCarriageway(All[I].At.X, All[I].At.Y, &Away); return Away > FrontNearStreet; });
        if (Its.Num() == 0) continue;
        const auto Ray = [&](double R, double U, double O0, double O1, FHitResult& Hit)
        {
            const FVector At = From + Right * R + FVector(0., 0., U);
            return World.LineTraceSingleByObjectType(Hit, At + Out * O0, At + Out * O1, FCollisionObjectQueryParams(ECC_WorldStatic), Query);
        };
        FHitResult Hit;
        // Where another house stands right before it nobody comes by.
        if (bBody && Ray((Low + High) * .5, 170., 25., 210., Hit) && Hit.GetComponent() && Hit.GetComponent()->Bounds.BoxExtent.Z > 350.) { ++Refused; continue; }

        FPlan Plan;
        PalmFrontShapes::FWall& Is = Plan.Is;
        Is.bStreet = bStreet;
        Is.bVeils = !bGlass;
        Is.Seed = HashCombine(Seed, uint32(FMath::RoundToInt32(Out.Rotation().Yaw / 15.) + 24));
        TArray<PalmFrontShapes::FHole> Taken;
        if (West)
            for (const FPalmShopSite& Site : West->Sites())
            {
                const FVector At = Site.At.GetLocation();
                if ((Site.At.GetUnitAxis(EAxis::X) | Out) < .9 || FMath::Abs((At - From) | Out) > 260. || Along(At) < Left - FrontShopHalf - Site.Gap || Along(At) > End + FrontShopHalf) continue;
                Taken.Add({PalmFrontShapes::EHole::Taken, Along(At) + Site.Gap * .5, FrontShopHalf * 2. + Site.Gap, 0., 400.});
            }
        const auto InShop = [&Taken](double R) { return Taken.ContainsByPredicate([R](const PalmFrontShapes::FHole& Each) { return FMath::Abs(R - Each.At) < Each.Wide * .5; }); };
        if (bBody)
        {
            // The wall is felt all along: where there is none, or something stands before it, it is left as it is.
            enum EFelt : uint8 { Bare, Full, Void };
            const auto Feel = [&](double R)
            {
                for (const double U : {70., 200., 335.})
                {
                    if (!Ray(R, U, 72., -14., Hit)) return Void;
                    if (((Hit.ImpactPoint - From) | Out) > 7.) return Full;
                }
                return Bare;
            };
            const auto Edge = [&](double Good, double Bad)
            {
                for (int32 K = 0; K < 6; ++K) { const double Mid = (Good + Bad) * .5; (Feel(Mid) == Bare ? Good : Bad) = Mid; }
                return Good;
            };
            const int32 Many = FMath::Max(FMath::RoundToInt32((End - Left - 16.) / 75.), 2);
            TArray<EFelt> Felt;
            const auto At = [&](int32 K) { return Left + 8. + (End - Left - 16.) * K / Many; };
            for (int32 K = 0; K <= Many; ++K) Felt.Add(InShop(At(K)) ? Bare : Feel(At(K)));
            int32 A = 0, B = Many, Good = 0;
            while (A <= Many && Felt[A] != Bare) ++A;
            while (B >= 0 && Felt[B] != Bare) --B;
            for (const EFelt Each : Felt) Good += Each == Bare ? 1 : 0;
            if (A >= B || Good * 2 < Many) { ++Refused; continue; }
            const double NewLeft = A > 0 ? Edge(At(A), At(A - 1)) : Left, NewEnd = B < Many ? Edge(At(B), At(B + 1)) : End;
            for (int32 K = A; K <= B; ++K)
            {
                if (Felt[K] == Bare) continue;
                int32 L = K;
                while (Felt[L + 1] != Bare) ++L;
                const double R0 = Edge(At(K - 1), At(K)), R1 = Edge(At(L + 1), At(L));
                Taken.Add({PalmFrontShapes::EHole::Taken, (R0 + R1) * .5, R1 - R0 + 6., 0., 400.});
                ++Held;
                K = L;
            }
            Left = NewLeft;
            End = NewEnd;
        }
        // Everything is reckoned from the middle of the wall on the ground before it.
        const double Mid = (Left + End) * .5;
        Plan.At = FTransform(FRotationMatrix::MakeFromXZ(Out, FVector::UpVector).ToQuat(), From + Right * Mid);
        Is.Left = Left - Mid;
        Is.Right = End - Mid;
        double Ground = 1.e9;
        int32 Slabs = 0;
        double Eave = 1.e9;
        for (const double Share : {.12, .5, .88})
        {
            const FVector At = From + Right * FMath::Lerp(Left, End, Share);
            if (World.LineTraceSingleByObjectType(Hit, At + Out * 130. + FVector(0., 0., 190.), At + Out * 130. - FVector(0., 0., 260.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)) Ground = FMath::Min(Ground, Hit.ImpactPoint.Z - Foot.Z);
            if (bBody && World.LineTraceSingleByObjectType(Hit, At + Out * 108. + FVector(0., 0., 300.), At + Out * 108. + FVector(0., 0., 470.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)) { ++Slabs; Eave = FMath::Min(Eave, Hit.ImpactPoint.Z - Foot.Z); }
        }
        for (double R = Left; R <= End; R += 150.)
        {
            FVector Point, Way;
            if (PalmBeachWalk::StripNear(From + Right * R, 240., Point, Way))
                if (const double Away = (Point - From) | Out; Away > 30.) Is.Path = FMath::Min(Is.Path, Away);
        }
        Is.Ground = Ground > 1.e8 ? 0. : Ground;
        Is.Eave = Slabs > 1 ? Eave : 0.;
        Taken.Sort([](const PalmFrontShapes::FHole& X, const PalmFrontShapes::FHole& Y) { return X.At - X.Wide * .5 < Y.At - Y.Wide * .5; });
        for (PalmFrontShapes::FHole Each : Taken)
        {
            // Two with less than a hand between them are one. None reaches beyond the corners.
            double R0 = FMath::Max(Each.At - Each.Wide * .5 - Mid, Is.Left), R1 = FMath::Min(Each.At + Each.Wide * .5 - Mid, Is.Right);
            if (Is.Holes.Num() && R0 < Is.Holes.Last().At + Is.Holes.Last().Wide * .5 + 34.) { const PalmFrontShapes::FHole Last = Is.Holes.Pop(); R0 = Last.At - Last.Wide * .5; R1 = FMath::Max(R1, Last.At + Last.Wide * .5); }
            if (R1 - R0 > 1.) Is.Holes.Add({PalmFrontShapes::EHole::Taken, (R0 + R1) * .5, R1 - R0, 0., 400.});
        }
        const int32 Others = Is.Holes.Num();
        int32 Built = 0;
        for (const int32 I : Its)
        {
            const FSeen& Each = All[I];
            const double R = Along(Each.At) - Mid, Half = Each.Wide * .5 + 17.;
            bool bFree = R - Half > Is.Left && R + Half < Is.Right;
            for (int32 K = 0; K < Others; ++K) bFree &= FMath::Abs(R - Is.Holes[K].At) > Half + Is.Holes[K].Wide * .5;
            for (int32 K = Others; K < Is.Holes.Num(); ++K) bFree &= FMath::Abs(R - Is.Holes[K].At) > Half + Is.Holes[K].Wide * .5 + 8.;
            if (!bFree) continue;
            Is.Holes.Add({PalmFrontShapes::EHole(FMath::Clamp(Each.Kind, 0, 3)), R, Each.Wide, Each.At.Z - Foot.Z - Each.High * .5, Each.At.Z - Foot.Z + Each.High * .5});
            ++Built;
        }
        // Behind the shops nothing is left to build on when they fill it.
        double Room = Is.Right - Is.Left;
        for (int32 K = 0; K < Others; ++K) Room -= Is.Holes[K].Wide;
        if (bStreet ? Room < 60. : Built == 0) continue;
        Plan.House = int32(&House - Houses.GetData());
        Plans.Add(MoveTemp(Plan));
    }
}

void UPalmFrontage::Choose()
{
    // Greedy, the houses one after the other: each looks at those round it that have chosen.
    TArray<int32> Looks;
    Looks.Init(INDEX_NONE, Houses.Num());
    for (int32 I = 0; I < Plans.Num(); ++I)
    {
        FPlan& Plan = Plans[I];
        const FVector Here = Plan.At.GetLocation();
        int32& Look = Looks[Plan.House];
        if (Look == INDEX_NONE)
        {
            // By the dice, or, where the house has a colour of its own, one of the four that are nearest to it.
            TArray<int32, TInlineAllocator<PalmFrontShapes::Looks>> By;
            for (int32 K = 0; K < PalmFrontShapes::Looks; ++K) By.Add((Plan.Is.Seed + K * 3) % PalmFrontShapes::Looks);
            FLinearColor Above;
            if (FrontColourAbove(*GetWorld(), Houses[Plan.House].Part.Get(), Above))
            {
                const auto Off = [&Above](int32 Of) { const FLinearColor D = PalmFrontShapes::WallSeen(Of) - Above; return D.R * D.R + D.G * D.G + D.B * D.B; };
                By.Sort([&Off](int32 A, int32 B) { return Off(A) < Off(B); });
                By.SetNum(4);
                ++Matched;
            }
            Look = By[0];
            for (const int32 Each : By)
            {
                bool bAlone = true;
                for (int32 K = 0; K < I; ++K) bAlone &= Plans[K].House == Plan.House || Looks[Plans[K].House] != Each || FVector::DistSquared2D(Plans[K].At.GetLocation(), Here) > FMath::Square(6500.);
                if (bAlone) { Look = Each; break; }
            }
        }
        Plan.Is.Look = Look;
        Plan.Is.bBusy = FrontRoll(Plan.Is.Seed, 3) < .7f;
    }
    // Who keeps which shop: each takes the name whose like is farthest away, and rather not what its neighbours sell.
    struct FNamed { FVector At; int32 Name; };
    TArray<FNamed> Named;
    double Apart = 1.e9;
    for (FPlan& Plan : Plans)
        for (PalmFrontShapes::FHole& Hole : Plan.Is.Holes)
        {
            if (Hole.Kind != PalmFrontShapes::EHole::Shop) continue;
            constexpr double Sight = 16000., Beside = 4500.;
            const FVector At = Plan.At.TransformPosition(FVector(PalmFrontShapes::Depth, -Hole.At, 0.));
            const int32 First = int32(HashCombine(Plan.Is.Seed, uint32(FMath::RoundToInt32(Hole.At) + 9000)) % uint32(PalmFrontArt::Names));
            double Most = -1., Nearest = 1.e9;
            for (int32 Try = 0; Try < PalmFrontArt::Names; ++Try)
            {
                const int32 Name = (First + Try * 5) % PalmFrontArt::Names, Room = PalmFrontArt::RoomOf(Name);
                double Same = 1.e9, Alike = Beside;
                for (const FNamed& Each : Named)
                {
                    const double Off = FVector::Dist2D(Each.At, At);
                    if (Each.Name == Name) Same = FMath::Min(Same, Off);
                    if (PalmFrontArt::RoomOf(Each.Name) == Room) Alike = FMath::Min(Alike, Off);
                }
                const double Good = FMath::Min(Same, Sight) / Sight * 2. + Alike / Beside;
                if (Good > Most + .001) { Most = Good; Hole.Name = Name; Nearest = Same; }
            }
            Named.Add({At, Hole.Name});
            Apart = FMath::Min(Apart, Nearest);
        }
    NamesApart = Named.Num() > 1 && Apart < 1.e8 ? FMath::RoundToInt32(Apart / 100.) : 0;
    // Where two walls of a house meet that both stand out, the one that is longer goes round the corner.
    for (FPlan& Plan : Plans)
        for (const FPlan& Other : Plans)
        {
            if (Other.House != Plan.House || !Plan.Is.bStreet || !Other.Is.bStreet || FMath::Abs(Other.At.GetUnitAxis(EAxis::X) | Plan.At.GetUnitAxis(EAxis::X)) > .1 || Plan.Is.Right - Plan.Is.Left < Other.Is.Right - Other.Is.Left) continue;
            const FVector To = Plan.At.InverseTransformPosition(Other.At.GetLocation()), Faces = Plan.At.InverseTransformVectorNoScale(Other.At.GetUnitAxis(EAxis::X));
            const double R = -To.Y;
            if (FMath::Abs(To.X + (Other.Is.Right - Other.Is.Left) * .5) > 60.) continue;
            if (Faces.Y < 0. && FMath::Abs(R - Plan.Is.Right) < 30.) Plan.Is.Right += PalmFrontShapes::Depth;
            else if (Faces.Y > 0. && FMath::Abs(R - Plan.Is.Left) < 30.) Plan.Is.Left -= PalmFrontShapes::Depth;
        }
}

void UPalmFrontage::Shape()
{
    Shaping = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Into = Stock, All = Plans]()
    {
        const double From = FPlatformTime::Seconds();
        // House by house, as many at once as there are hands for; what is theirs together is counted in the end.
        struct FShare { TArray<FStock::FGlass> Glass; TArray<PalmFrontShapes::FLamp> Lamps; TArray<PalmFrontShapes::FEdge> Rims; int32 Windows = 0, Doors = 0, Signs = 0, Awnings = 0; };
        TArray<FIntPoint> Runs;
        for (int32 I = 0; I < All.Num(); ++I)
        {
            if (I == 0 || All[I].House != All[I - 1].House) Runs.Add(FIntPoint(I, I));
            Runs.Last().Y = I + 1;
        }
        TArray<FShare> Shares;
        Shares.SetNum(Runs.Num());
        Into->Parts.SetNum(Runs.Num());
        ParallelFor(Runs.Num(), [&Into, &All, &Runs, &Shares](int32 Run)
        {
            FStock::FPart& Part = Into->Parts[Run];
            FShare& Its = Shares[Run];
            Part.At = All[Runs[Run].X].At;
            FPalmModel Far, Near, Cards, Dirt, Flaps;
            for (int32 I = Runs[Run].X; I < Runs[Run].Y; ++I)
            {
                const FPlan& Plan = All[I];
                const FTransform To = Plan.At.GetRelativeTransform(Part.At);
                PalmFrontShapes::FMade Made;
                PalmFrontShapes::Storey(Plan.Is, Made);
                Its.Windows += Made.Windows;
                Its.Doors += Made.Doors;
                Its.Signs += Made.Signs;
                Its.Awnings += Made.Awnings;
                for (const PalmFrontShapes::FPane& Each : Made.Panes)
                    Its.Glass.Add({FTransform(Plan.At.GetRotation(), Plan.At.TransformPosition(FVector(Each.Face, -Each.At, Each.Up)), FVector(1., Each.Wide, Each.High)), Each});
                FPalmModel Lit;
                for (const PalmFrontShapes::FLamp& Each : Made.Lamps)
                {
                    const double R = Each.At.X, U = Each.At.Y, O = Each.At.Z, Wall = Plan.Is.bStreet ? PalmFrontShapes::Depth + 4.2 : 4.2, Ground = Plan.Is.Ground + 3.;
                    const FVector2f Uv0(0.f, 0.f), Uv1(1.f, 1.f);
                    if (Each.bDown) Lit.Quad(FVector(R - 170., Ground, O - 130.), FVector(R + 170., Ground, O - 130.), FVector(R + 170., Ground, O + 170.), FVector(R - 170., Ground, O + 170.), Uv0, Uv1, FPalmModel::Solid);
                    else Lit.Quad(FVector(R - 80., U + 110., Wall), FVector(R + 80., U + 110., Wall), FVector(R + 80., U - 110., Wall), FVector(R - 80., U - 110., Wall), Uv0, Uv1, FPalmModel::Solid);
                    Its.Lamps.Add({Plan.At.TransformPosition(FVector(O, -R, U)), Each.Glow, Each.bDown, float(Plan.At.Rotator().Yaw)});
                }
                // What is lit behind the glass of a shop or a door falls on the pavement before it.
                for (const PalmFrontShapes::FPane& Each : Made.Panes)
                {
                    if (!Each.bLit || Each.Sill > 60.f || Each.Veil >= 1.f || !Plan.Is.bStreet) continue;
                    const double Half = Each.Wide * .5 + 80., From0 = PalmFrontShapes::Depth + 6., Out = From0 + (Each.Room < 2 ? 250. : 360.), Ground = Plan.Is.Ground + 3.4;
                    Lit.Quad(FVector(Each.At - Half, Ground, From0), FVector(Each.At + Half, Ground, From0), FVector(Each.At + Half, Ground, Out), FVector(Each.At - Half, Ground, Out), FVector2f(0.f, .5f), FVector2f(1.f, 1.f), FPalmModel::Solid);
                }
                for (const PalmFrontShapes::FHem& Each : Made.Hems)
                {
                    const auto End = [&](double Side) { return Plan.At.TransformPosition(FVector(Each.At.Z, Side * Each.Wide * .5 - Each.At.X, Each.At.Y)); };
                    Its.Rims.Add({End(1.), End(-1.), Plan.At.GetLocation().Z + Plan.Is.Ground});
                }
                FrontJoin(Far, Made.Far, To);
                FrontJoin(Near, Made.Near, To);
                FrontJoin(Cards, Lit, To);
                FrontJoin(Dirt, Made.Dirt, To);
                FrontJoin(Flaps, Made.Flaps, To);
                for (const FBox& Each : Made.Bodies) Part.Bodies.Add(Each.TransformBy(To));
                for (const FBox& Each : Made.Screwed) Part.Screwed.Add(Each.TransformBy(To));
            }
            Part.Far = FPalmCast::Of(Far);
            Part.Near = FPalmCast::Of(Near);
            Part.Cards = FPalmCast::Of(Cards);
            Part.Dirt = FPalmCast::Of(Dirt);
            Part.Flaps = FPalmCast::Of(Flaps);
        }, FrontQuietly);
        for (int32 Run = 0; Run < Runs.Num(); ++Run)
        {
            FShare& Its = Shares[Run];
            Into->Glass.Append(MoveTemp(Its.Glass));
            Into->Lamps.Append(MoveTemp(Its.Lamps));
            Into->Rims.Append(MoveTemp(Its.Rims));
            Into->Windows += Its.Windows;
            Into->Doors += Its.Doors;
            Into->Signs += Its.Signs;
            Into->Awnings += Its.Awnings;
            Into->Tris += Into->Parts[Run].Far.Tris + Into->Parts[Run].Near.Tris + Into->Parts[Run].Flaps.Tris;
        }
        // One sheet of glass, a centimetre square, that every window stretches.
        FPalmModel Sheet;
        Sheet.Quad(FVector(-.5, .5, 0.), FVector(.5, .5, 0.), FVector(.5, -.5, 0.), FVector(-.5, -.5, 0.), FVector2f(0.f, 0.f), FVector2f(1.f, 1.f), FPalmModel::Solid);
        Into->Pane = FPalmCast::Of(Sheet);
        Into->Shaped = FPlatformTime::Seconds() - From;
    });
}

UMaterialInterface* UPalmFrontage::Skin(int32 Slot) const { return Stage != EStage::Nothing && Skins.Num() > FPalmModel::Slots && Skins.IsValidIndex(Slot) ? Skins[Slot].Get() : nullptr; }

void UPalmFrontage::Soak(UMaterialInstanceDynamic* Skin, float Wet)
{
    if (!Skin) return;
    const float Dry = 1.f - .20f * Wet;
    Skin->SetVectorParameterValue(TEXT("Tint"), FLinearColor(Dry, Dry, Dry, 1.f));
    // Blue is how smooth it is at least; without a sheet for that the one number for all of it does.
    Skin->SetVectorParameterValue(TEXT("MaskMinimum"), FLinearColor(0.f, 0.f, .36f * Wet, 0.f));
    Skin->SetScalarParameterValue(TEXT("Roughness"), FMath::Lerp(.62f, .36f, Wet));
}

float UPalmFrontage::Gust(const UWorld* World)
{
    // There is always some wind from the sea, and with the rain it blows.
    return FMath::Clamp(CVarFrontBreeze.GetValueOnGameThread(), 0.f, 2.f) * FMath::Lerp(.35f, 1.f, FMath::Clamp(PalmCity::Now(World).Rain, 0.f, 1.f));
}

UMaterialInstanceDynamic* UPalmFrontage::Paint(int32 Slot, UMaterialInterface* Of)
{
    UMaterialInstanceDynamic* const Made = UMaterialInstanceDynamic::Create(Of ? Of : Base[Slot == FPalmModel::Cut ? 1 : 0].Get(), this);
    if (!Made || Kept.Num() < 4) return Made;
    const bool bLamp = Slot == FPalmModel::Lamp;
    UTexture* const Picture = Cast<UTexture>(Kept[bLamp ? 3 : 0]);
    Made->SetTextureParameterValue(TEXT("Albedo"), Picture);
    Made->SetTextureParameterValue(TEXT("EmissiveMap"), Picture);
    Made->SetVectorParameterValue(TEXT("Tint"), FLinearColor::White);
    Made->SetVectorParameterValue(TEXT("Glow"), FLinearColor::Black);
    Made->SetVectorParameterValue(TEXT("UVScale"), FLinearColor(1.f, 1.f, 0.f, 0.f));
    Made->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor(0.f, 0.f, 0.f, 0.f));
    Made->SetScalarParameterValue(TEXT("Roughness"), .45f);
    Made->SetScalarParameterValue(TEXT("Metallic"), 0.f);
    Made->SetScalarParameterValue(TEXT("Opacity"), 1.f);
    Made->SetScalarParameterValue(TEXT("UseSurfaceMask"), bLamp ? 0.f : 1.f);
    if (bLamp) return Made;
    Made->SetTextureParameterValue(TEXT("Normals"), Cast<UTexture>(Kept[1]));
    Made->SetTextureParameterValue(TEXT("SurfaceMask"), Cast<UTexture>(Kept[2]));
    return Made;
}

bool UPalmFrontage::Dye()
{
    const FIntPoint Sheet(PalmFrontArt::Side, PalmFrontArt::Side);
    PalmCity::Did(TEXT("front picture"));
    switch (Next++)
    {
    case 0: Kept.Add(FPalmPaper::Texture(Sheet, Stock->Colour, true)); Stock->Colour.Empty(); return false;
    case 1: Kept.Add(FrontSheet(Sheet, Stock->Bumps)); Stock->Bumps.Empty(); return false;
    case 2: Kept.Add(FrontSheet(Sheet, Stock->Shine)); Stock->Shine.Empty(); return false;
    case 3: Kept.Add(FPalmPaper::Texture(FIntPoint(PalmFrontArt::BoardWide, PalmFrontArt::BoardHigh), Stock->Boards, true)); Stock->Boards.Empty(); return false;
    case 4:
        for (int32 Slot = 0; Slot < FPalmModel::Slots; ++Slot) Skins.Add(Paint(Slot));
        if (Base[6]) Hem = Paint(FPalmModel::Solid, Base[6]);
        Skins.Add(Base[3] ? UMaterialInstanceDynamic::Create(Base[3], this) : nullptr);
        if (Skins.Last()) Skins.Last()->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.f, .70f, .40f) * 8.f);
        if (UTexture2D* const Stains = Base[5] && Stock->Soil.Num() ? FPalmPaper::Texture(FIntPoint(PalmFrontStains::Side, PalmFrontStains::Side), Stock->Soil, true) : nullptr)
        {
            Soil = UMaterialInstanceDynamic::Create(Base[5], this);
            if (Soil) Soil->SetTextureParameterValue(TEXT("Stains"), Stains);
            Kept.Add(Stains);
        }
        Stock->Soil.Empty();
        return false;
    default: break;
    }
    const int32 Room = Next - 6;
    Lights = bFurnished && !Rooms ? 0.f : 1.f;
    if (bFurnished)
    {
        UMaterialInstanceDynamic* const Made = UMaterialInstanceDynamic::Create(Base[4], this);
        if (Made && Rooms) Made->SetTextureParameterValue(TEXT("Rooms"), Rooms);
        Panes.Add(Made);
        return true;
    }
    if (bGlass)
    {
        UTexture2D* const Painted = FPalmPaper::Texture(FIntPoint(PalmFrontArt::RoomWide * 5, PalmFrontArt::RoomWide * PalmFrontArt::Rooms), Stock->Rooms, false);
        UMaterialInstanceDynamic* const Made = UMaterialInstanceDynamic::Create(Base[2], this);
        Kept.Add(Painted);
        Stock->Rooms.Empty();
        if (Made && Painted) Made->SetTextureParameterValue(TEXT("Rooms"), Painted);
        Panes.Add(Made);
        return true;
    }
    UTextureCube* const Cube = FrontCube(Stock->Cubes[Room]);
    UMaterialInstanceDynamic* const Made = Cube ? UMaterialInstanceDynamic::Create(Base[2], this) : nullptr;
    Kept.Add(Cube);
    Stock->Cubes[Room].Empty();
    // It picks one of four by the place; here all four are the same.
    for (const TCHAR* const Name : {TEXT("Interior TexCube"), TEXT("Param"), TEXT("Param_1"), TEXT("Param_2")}) if (Made) Made->SetTextureParameterValue(Name, Cube);
    if (Made) Made->SetScalarParameterValue(TEXT("Tiling"), 1.f);
    Panes.Add(Made);
    return Room + 1 >= PalmFrontArt::Rooms;
}

UStaticMeshComponent* UPalmFrontage::Put(UStaticMesh* Mesh, const FTransform& At, float Far, bool bBody, bool bShadow)
{
    if (!Mesh || !IsValid(Holder)) return nullptr;
    Kept.Add(Mesh);
    UStaticMeshComponent* const Part = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
    Holder->AddInstanceComponent(Part);
    Part->SetMobility(EComponentMobility::Movable);
    Part->SetStaticMesh(Mesh);
    if (bBody) Part->SetCollisionProfileName(TEXT("BlockAll")); else Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetGenerateOverlapEvents(false);
    Part->SetCanEverAffectNavigation(false);
    Part->SetCastShadow(bShadow);
    Part->SetReceivesDecals(bBody);
    Part->SetVisibleInRayTracing(false);
    Part->bAffectDistanceFieldLighting = false;
    Part->bAffectDynamicIndirectLighting = false;
    Part->SetupAttachment(Holder->GetRootComponent());
    Part->SetRelativeTransform(At);
    Part->SetCullDistance(Far);
    Part->RegisterComponent();
    return Part;
}

void UPalmFrontage::Build(int32 I)
{
    const FStock::FPart& Part = Stock->Parts[I];
    const TArray<UMaterialInterface*> By = {Skins[0].Get(), Skins[1].Get(), Skins[2].Get()};
    Put(Part.Far.Mesh(this, By, Part.Bodies), Part.At, 30000.f, true, true);
    // A pipe or a box without its shadow looks as if it were painted on the wall, and there are but a few near enough at a time.
    Put(Part.Near.Mesh(this, By), Part.At, 4200.f, false, true);
    // What moves by itself has no shadow, or those of the whole house would be drawn anew in every frame.
    Put(Part.Flaps.Mesh(this, {Hem ? static_cast<UMaterialInterface*>(Hem) : By[0]}), Part.At, 16000.f, false, false);
    if (Skins[FPalmModel::Slots])
        if (UStaticMeshComponent* const Card = Put(Part.Cards.Mesh(this, {Skins[FPalmModel::Slots].Get()}), Part.At, 11000.f, false, false)) { Card->SetVisibility(false); Cards.Add(Card); }
    // It darkens the wall before anything that shines or runs down there is laid over it.
    if (Soil)
        if (UStaticMeshComponent* const Dirt = Put(Part.Dirt.Mesh(this, {Soil.Get()}), Part.At, 6500.f, false, false)) { Dirt->SetTranslucentSortPriority(-4); Soiled.Add(Dirt); }
#if PALM_TELLS_WALLS
    for (const FBox& Each : Part.Screwed) FPalmWallBusy::Add(GetWorld(), Each.TransformBy(Part.At));
#endif
    PalmCity::Did(TEXT("front"));
}

void UPalmFrontage::Furnish()
{
    if (Rooms || Suite) return;
    Suite = MakeShared<FSuite, ESPMode::ThreadSafe>();
    // The first game on a machine finds out what the rooms look like and writes it down, which takes some seconds of all hands that have nothing better to do. All others read it.
    Furnishing = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Into = Suite, Path = FPaths::ProjectSavedDir() / TEXT("PalmRooms.bin")]()
    {
        constexpr int32 Many = PalmFrontRooms::Rooms;
        const double From = FPlatformTime::Seconds();
        const int32 Whole = FrontSuiteStart(PalmFrontRooms::Copies);
        const uint32 Head[] = {FrontSuiteIs, PalmFrontRooms::Mark(), uint32(Whole)};
        static_assert(sizeof(Head) == FrontSuiteHead);
        Into->bKept = FFileHelper::LoadFileToArray(Into->Bytes, *Path, FILEREAD_Silent) && Into->Bytes.Num() == Whole && FMemory::Memcmp(Into->Bytes.GetData(), Head, sizeof(Head)) == 0;
        if (!Into->bKept)
        {
            Into->Bytes.SetNumUninitialized(Whole);
            FMemory::Memcpy(Into->Bytes.GetData(), Head, sizeof(Head));
            ParallelFor(Many, [&Into](int32 I)
            {
                if (Into->bStop) return;
                // The last ones are the longest work.
                const int32 Kind = Many - 1 - I;
                FPalmPicture Large;
                TArray<FPalmPicture> All;
                PalmFrontRooms::Row(Kind, Large);
                PalmFrontRooms::Halves(Large, All);
                for (int32 M = 0; M < PalmFrontRooms::Copies; ++M)
                {
                    TArray<uint8> Packed;
                    Packed.Reserve(FrontSuiteBytes(M) / Many);
                    PalmFrontRooms::Pack(All[M], Packed);
                    FMemory::Memcpy(&Into->Bytes[FrontSuiteStart(M) + Kind * Packed.Num()], Packed.GetData(), Packed.Num());
                }
            }, FrontQuietly);
            // Whole or not at all: it gets its name when it is written.
            const FString Half = Path + TEXT(".half");
            if (!Into->bStop && FFileHelper::SaveArrayToFile(Into->Bytes, *Half)) IFileManager::Get().Move(*Path, *Half, true, true, false, true);
        }
        Into->Took = FPlatformTime::Seconds() - From;
    }, UE::Tasks::ETaskPriority::BackgroundNormal);
}

void UPalmFrontage::Hang()
{
    if (!Suite || !Furnishing.IsCompleted()) return;
    const bool bLate = Stage == EStage::Stands;
    Rooms = FrontSuite(Suite->Bytes);
    if (Panes.Num() && Panes[0] && Rooms && bFurnished) Panes[0]->SetTextureParameterValue(TEXT("Rooms"), Rooms);
    UE_LOG(LogTemp, Display, TEXT("PALM_ROOMSET rooms=%d kept=%d late=%d bytes=%d made=%d ms=%.0f"), PalmFrontRooms::Rooms, Suite->bKept ? 1 : 0, bLate ? 1 : 0, Suite->Bytes.Num(), Rooms ? 1 : 0, Suite->Took * 1000.);
    PalmCity::Did(TEXT("front rooms"));
    // Behind the black picture they are simply there; seen, the lamps go on. And if there is no such picture all is put up anew with the painted rooms.
    if (!bLate && Rooms) Lights = 1.f;
    if (!Rooms) { Base[4] = nullptr; bWanted = !bWanted; }
    Suite.Reset();
    Furnishing = UE::Tasks::FTask();
}

void UPalmFrontage::Glaze()
{
    // All panes of the town are one part where the glass is ours: each has its own numbers.
    for (int32 Which = 0; Which < Panes.Num(); ++Which)
    {
        TArray<FTransform> At;
        TArray<TStaticArray<float, GlassNumbers>> Numbers;
        for (int32 I = 0; I < Stock->Glass.Num(); ++I)
        {
            const FStock::FGlass& Each = Stock->Glass[I];
            const int32 Room = bFurnished ? Each.Is.Room : FrontPainted(Each.Is.Room);
            if (!bGlass && Room != Which) continue;
            At.Add(Each.At);
            TStaticArray<float, GlassNumbers>& Its = Numbers.AddDefaulted_GetRef();
            Its[0] = float(Room);
            Its[1] = Each.Is.bLit ? (Room < 6 ? .95f : 1.35f) : .12f;
            Its[2] = 0.f;           // whoever walked about in there looked cut out of paper
            Its[3] = float(Each.Is.Wide);
            Its[4] = float(Each.Is.High);
            Its[5] = Each.Is.Veil;
            Its[6] = Each.Is.Sill;
            if (!bFurnished) continue;
            // How far to one side of its room a window is, turned left to right or not; the lamps are not all alike, and in some empty rooms there are none.
            const float Luck = FrontRoll(uint32(I), 41u), Dim = .86f + .28f * FrontRoll(uint32(I), 43u);
            const bool bHome = Room > 1 && Room < 6;
            Its[0] += bHome ? .2f + .6f * FrontRoll(uint32(I), 42u) : .5f;
            Its[1] = (bHome ? .60f : Room < 2 ? .72f : .80f) * Dim * (Each.Is.bLit || Luck > .45f ? 1.f : .10f);
            Its[2] = 1.f + 59.f * Luck;
        }
        UStaticMesh* const Sheet = At.Num() && Panes[Which] ? Stock->Pane.Mesh(this, {Panes[Which].Get()}) : nullptr;
        // Of so many alike each is left out where it stood wholly behind something in the frame before. After a post had gone by close to the camera that was a frame too late, and
        // for so long one saw the old window. So each counts as much bigger than it is, four times its size to all sides and three metres out: it is but two triangles.
        if (Sheet) Sheet->SetExtendedBounds(FBoxSphereBounds(FBox(FVector(-10., -4.5, -4.5), FVector(300., 4.5, 4.5))));
        UInstancedStaticMeshComponent* const Many = PalmTinyMany(Holder, Sheet, false, false);
        if (!Many) continue;
        Kept.Add(Sheet);
        if (bGlass) Many->SetNumCustomDataFloats(GlassNumbers);
        Many->SetCullDistances(24000, 26000);
        Many->AddInstances(At, false, true);
        if (bGlass) for (int32 I = 0; I < At.Num(); ++I) Many->SetCustomData(I, MakeArrayView(Numbers[I].GetData(), GlassNumbers), false);
        Many->RegisterComponent();
    }
}

void UPalmFrontage::Shine(float Night)
{
    NightShown = Night;
    if (Skins.IsValidIndex(FPalmModel::Lamp) && Skins[FPalmModel::Lamp]) Skins[FPalmModel::Lamp]->SetVectorParameterValue(TEXT("Glow"), FLinearColor::White * (FMath::Lerp(.30f, 3.f, Night) * Bright));
    if (Skins.IsValidIndex(FPalmModel::Slots) && Skins[FPalmModel::Slots]) Skins[FPalmModel::Slots]->SetScalarParameterValue(TEXT("Glow"), FMath::Lerp(.095f, .17f, WetShown) * Night * Bright / 8.f);        // wet slabs throw back more of it
    // By day a room is a dark place beside the sunny street.
    const float Lit = FMath::Lerp(.30f, 1.f, Night) * Bright * Lights;
    for (int32 I = 0; I < Panes.Num(); ++I)
        if (Panes[I]) Panes[I]->SetScalarParameterValue(bGlass ? TEXT("Lit") : TEXT("Brightness"), bGlass ? Lit : Lit * (I == 5 ? .12f : I < 6 ? .95f : 1.35f));
    if (bFurnished && Panes.Num() && Panes[0]) Panes[0]->SetScalarParameterValue(TEXT("Day"), FMath::Square(1.f - Night) * Lights);
    for (const TWeakObjectPtr<UStaticMeshComponent>& Each : Cards) if (UStaticMeshComponent* const Card = Each.Get()) Card->SetVisibility(Night > .02f);
}

void UPalmFrontage::Throw(float DeltaSeconds, float Night, const FVector& Eye, const FVector& Ahead)
{
    const UWorld* const World = GetWorld();
    // Where the frames come late half of them do, until it is well again.
    bFew = PalmCity::Now(World).Late > (bFew ? .08f : .2f);
    const int32 Real = Night > 0.f ? FMath::Clamp(CVarFrontLights.GetValueOnGameThread(), 0, 4) / (bFew ? 2 : 1) : 0;
    if (const double Now = World->GetTimeSeconds(); Now >= ChooseAt)
    {
        ChooseAt = Now + .3;
        Best.Reset();
        const FVector Near = Eye + Ahead * 350.;
        while (Best.Num() < Real)
        {
            int32 First = INDEX_NONE;
            double Off = FMath::Square(2600.);
            for (int32 I = 0; I < Lamps.Num() + Guests.Num(); ++I)
            {
                double D = FVector::DistSquared(LampAt(I)->At, Near);
                if (D >= Off || Best.Contains(I)) continue;
                // One that is lit stays so until another is a good deal nearer.
                if (!Throws.ContainsByPredicate([I](const FThrow& Each) { return Each.At == I; })) D *= 1.4;
                if (D < Off) { Off = D; First = I; }
            }
            if (First == INDEX_NONE) break;
            Best.Add(First);
        }
    }
    if (Throws.Num() < Best.Num() && IsValid(Holder))
    {
        USpotLightComponent* const Lamp = NewObject<USpotLightComponent>(Holder, NAME_None, RF_Transient);
        Holder->AddInstanceComponent(Lamp);
        Lamp->SetMobility(EComponentMobility::Movable);
        Lamp->SetupAttachment(Holder->GetRootComponent());
        Lamp->SetIntensityUnits(ELightUnits::Candelas);
        Lamp->SetIntensity(0.f);
        Lamp->SetLightColor(FLinearColor(1.f, .74f, .46f));
        Lamp->SetAttenuationRadius(480.f);
        Lamp->SetInnerConeAngle(30.f);
        Lamp->SetOuterConeAngle(76.f);
        Lamp->SetSourceRadius(9.f);
        Lamp->SetSpecularScale(FMath::Lerp(.5f, 1.f, WetShown));
        Lamp->SetCastShadows(false);
        Lamp->MaxDrawDistance = 4500.f;
        Lamp->MaxDistanceFadeRange = 1000.f;
        Lamp->SetVisibility(false);
        Lamp->RegisterComponent();
        Throws.AddDefaulted_GetRef().Lamp = Lamp;
    }
    for (FThrow& Each : Throws)
    {
        USpotLightComponent* const Lamp = Each.Lamp.Get();
        if (!Lamp) continue;
        const bool bStays = Each.At != INDEX_NONE && Best.Contains(Each.At);
        if (!bStays && Each.Level <= 0.f)
        {
            Each.At = INDEX_NONE;
            for (const int32 I : Best) if (!Throws.ContainsByPredicate([I](const FThrow& Other) { return Other.At == I; })) { Each.At = I; break; }
            // It may have been taken away since they were chosen.
            const PalmFrontShapes::FLamp* const Its = LampAt(Each.At);
            if (!Its) { Each.At = INDEX_NONE; continue; }
            // One under a roof shines down, one on the wall is lit from before it: what one sees of it is the wall.
            const PalmFrontShapes::FLamp& To = *Its;
            Lamp->SetWorldLocationAndRotation(To.At + (To.bDown ? FVector::ZeroVector : FRotator(0., To.Yaw, 0.).Vector() * 26.), To.bDown ? FRotator(-86., To.Yaw, 0.) : FRotator(-24., To.Yaw + 180., 0.));
            Lamp->SetVisibility(true);
        }
        const PalmFrontShapes::FLamp* const Is = LampAt(Each.At);
        if (!Is)
        {
            // It was taken away while it was lit.
            Each.At = INDEX_NONE;
            Each.Level = 0.f;
            Lamp->SetVisibility(false);
            continue;
        }
        Each.Level = FMath::Clamp(Each.Level + (Best.Contains(Each.At) ? 1.f : -1.f) * DeltaSeconds / .5f, 0.f, 1.f);
        // Not only while it comes or goes: one that was lit at dusk gets stronger as the night falls.
        const float Want = (Is->bDown ? 15.f : 5.f) * Each.Level * Night * Bright;
        if (FMath::Abs(Want - Lamp->Intensity) > .05f) Lamp->SetIntensity(Want);
        if (Each.Level <= 0.f) { Lamp->SetVisibility(false); Each.At = INDEX_NONE; }
    }
}

bool UPalmFrontage::Step()
{
    switch (Stage)
    {
    case EStage::Waits:
        if (!Start()) return true;
        Stage = EStage::Dyes;
        return true;
    case EStage::Dyes:
        if (!Painting.IsCompleted()) return true;
        if (!Dye()) break;
        Next = 0;
        Stage = EStage::Looks;
        break;
    case EStage::Looks:
        // From here on the map has to be there.
        if (!Black.bGround) return true;
        if (!Look()) break;
        Next = 0;
        Stage = EStage::Asks;
        break;
    case EStage::Asks:
        // The houses get their bodies from UPalmHouses a little later; without that they are taken as the table has them.
        if (Next == 0 && ++Waited < 240 && !Houses.ContainsByPredicate([](const FHouse& Each) { const UStaticMeshComponent* const Part = Each.Part.Get(); return Part && Part->GetCollisionEnabled() != ECollisionEnabled::NoCollision; })) return true;
        if (Next < Houses.Num()) { Ask(Houses[Next++]); break; }
        if (!FrontColoursKnown(*GetWorld()) && ++Decides < 300) return true;
        Choose();
        // The new storefronts share the existing PBR sheets and parallax
        // windows. Group by unit for culling, not by pane or piece of trim.
        if (WalkFound && !FParse::Param(FCommandLine::Get(), TEXT("PalmNoBoardwalk")))
        {
            const int32 Before = Plans.Num();
            for (int32 K = 0; K < PalmBoardwalk::Count; ++K)
            {
                if (!(WalkFound & (1u << K))) continue;
                const auto& Spot = PalmBoardwalk::Row[K];
                FPlan& Block = Plans.AddDefaulted_GetRef();
                Block.At = FTransform(FVector(Spot.X, Spot.Y, Spot.Z));
                Block.House = Houses.Num() + K;
                Block.Is.bStreet = true;
                Block.Is.Look = Spot.Look;
                Block.Is.Left = -.5 * Spot.Width;
                Block.Is.Right = .5 * Spot.Width;
                Block.Is.Boardwalk = K;
            }
            UE_LOG(LogTemp, Display, TEXT("PALM_BOARDWALK units=%d mask=%u"), Plans.Num()-Before, WalkFound);
        }
        Shape();
        Stage = EStage::Shapes;
        break;
    case EStage::Shapes:
        if (!Shaping.IsCompleted()) return true;
        Next = 0;
        Stage = EStage::Builds;
        break;
    case EStage::Builds:
        if (Next < Stock->Parts.Num()) { Build(Next++); break; }
        Glaze();
        Lamps = MoveTemp(Stock->Lamps);
        Rims = MoveTemp(Stock->Rims);
        {
            int32 Whole = 0, Close = 0, Tenants = 0, Upper = 0;
            for (const FPlan& Each : Plans)
            {
                Whole += Each.Is.bStreet ? 1 : 0;
                Close += Each.Is.Path < 150. ? 1 : 0;
                Tenants += Each.Is.Boardwalk != INDEX_NONE ? 1 : 0;
            }
            for (const auto& Pane : Stock->Glass)
                if (Pane.Is.Face!=PalmFrontShapes::Glazed) ++Upper;
            UE_LOG(LogTemp, Display, TEXT("PALM_FRONTAGE street_units=%d upper_rooms=%d regular=%d"),
                Tenants,Upper,Stock->Parts.Num()-Tenants);
            UE_LOG(LogTemp, Display, TEXT("PALM_FRONTAGE done houses=%d of=%d walls=%d street=%d windows=%d doors=%d signs=%d awnings=%d panes=%d lamps=%d refused=%d held=%d close=%d matched=%d tris=%d names_apart=%d soiled=%d hems=%d glass=%s paint_ms=%.0f shape_ms=%.0f build_ms=%.0f"), Stock->Parts.Num(),
                Houses.Num()+Tenants, Plans.Num(), Whole, Stock->Windows, Stock->Doors, Stock->Signs, Stock->Awnings, Stock->Glass.Num(), Lamps.Num(), Refused, Held, Close, Matched, Stock->Tris, NamesApart, Soiled.Num(), Hem ? 1 : 0, bFurnished ? TEXT("rooms") : bGlass ? TEXT("new") : TEXT("old"), Stock->Painted * 1000.,
                Stock->Shaped * 1000., Seconds * 1000.);
        }
        // Thousands of small lists: the background throws them away.
        UE::Tasks::Launch(UE_SOURCE_LOCATION, [Old = MoveTemp(Stock)]() {});
        Stock.Reset();
        Plans.Empty();
        Stage = EStage::Stands;
        Shine(FrontNight(GetWorld()));
        break;
    default:
        break;
    }
    return Stage == EStage::Stands || Stage == EStage::Nothing;
}

void UPalmFrontage::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!World || !PalmMap::Of(World).bLanes) return;
    const UPalmWestEnd* const West = World->GetSubsystem<UPalmWestEnd>();
    const uint32 Raised = West && West->Sites().Num() ? West->Raised() : 0;
    // The shops may be put up anew, elsewhere; and the switch takes all away.
    if (Stage != EStage::Waits && (!CVarFrontage.GetValueOnGameThread() || (Stage != EStage::Nothing && !IsValid(Holder)) || Raised != Seen || (CVarFrontRooms.GetValueOnGameThread() != 0) != bWanted)) { Clear(); Seen = Raised; return; }
    Hang();
    if (!CVarFrontage.GetValueOnGameThread() || Stage == EStage::Nothing || !Black.Look(World)) return;
    if (Stage != EStage::Stands)
    {
        // Which shops there are is known long before the map has come: the pictures are painted meanwhile. If there are none it is not waited for them long.
        if (Raised == 0 && (!Black.bGround || (Stage == EStage::Waits && ++Waited < 240))) return;
        Seen = Raised;
        const double From = FPlatformTime::Seconds();
        // How long a picture takes behind the black nobody sees, but a house that rises after it everybody does.
        while (!Black.Build([this]() { return Step(); }) && Black.bNow && FPlatformTime::Seconds() - From < .04) {}
        Seconds += FPlatformTime::Seconds() - From;
        return;
    }
    if (Rooms && Lights < 1.f) { Lights = FMath::Min(1.f, Lights + DeltaSeconds / 1.5f); Shine(FrontNight(World)); }
    const APlayerController* const PC = World->GetFirstPlayerController();
    if (World->IsPaused() || !PC || !PC->PlayerCameraManager) return;
    const float Night = FrontNight(World), Rain = PalmCity::Now(World).Rain;
    if (const float Want = FMath::Clamp(CVarFrontBright.GetValueOnGameThread(), 0.f, 4.f); Want != Bright) { Bright = Want; NightShown = -1.f; }
    if (FMath::Abs(Night - NightShown) > .01f || (Night != NightShown && (Night <= 0.f || Night >= 1.f))) Shine(Night);
    if (bGlass && Panes.Num() && Panes[0] && (FMath::Abs(Rain - RainShown) > .04f || (Rain <= 0.f && RainShown > 0.f)))
    {
        RainShown = Rain;
        // With more of the drops that go by Wet a lit wall looks like a sieve. Those that go by Rain are few and clear, where the glass knows them.
        Panes[0]->SetScalarParameterValue(TEXT("Wet"), Rain * .16f);
        Panes[0]->SetScalarParameterValue(TEXT("Rain"), Rain);
    }
    if (const float Wet = FMath::Clamp(PalmCity::Now(World).Wet, 0.f, 1.f); FMath::Abs(Wet - WetShown) > .04f || (Wet <= 0.f && WetShown > 0.f))
    {
        WetShown = Wet;
        for (const int32 Slot : {int32(FPalmModel::Solid), int32(FPalmModel::Cut)}) if (Skins.IsValidIndex(Slot)) Soak(Skins[Slot], Wet);
        Soak(Hem, Wet);
        Shine(Night);
        for (const FThrow& Each : Throws) if (USpotLightComponent* const Lamp = Each.Lamp.Get()) Lamp->SetSpecularScale(FMath::Lerp(.5f, 1.f, Wet));
    }
    if (const float Pull = Gust(World); Hem && FMath::Abs(Pull - GustShown) > .02f)
    {
        GustShown = Pull;
        Hem->SetScalarParameterValue(TEXT("Gust"), Pull);
    }
    if (const float Want = FMath::Clamp(CVarFrontSoil.GetValueOnGameThread(), 0.f, 1.f); Soil && Want != SoilShown)
    {
        SoilShown = Want;
        Soil->SetScalarParameterValue(TEXT("Strength"), Want);
        for (const TWeakObjectPtr<UStaticMeshComponent>& Each : Soiled) if (UStaticMeshComponent* const Dirt = Each.Get()) Dirt->SetVisibility(Want > 0.f);
    }
    Throw(DeltaSeconds, Night, PC->PlayerCameraManager->GetCameraLocation(), PC->PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal2D());
}
