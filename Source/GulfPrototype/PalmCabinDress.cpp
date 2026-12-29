#include "PalmCabinDress.h"

#include "PalmPicture.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "HAL/IConsoleManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Compression.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Serialization/MemoryReader.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
TAutoConsoleVariable<int32> CVarCarCabin(TEXT("palm.CarCabin"), 1,
    TEXT("The leather, cloth, carbon, instruments and small parts inside the Calima R. 0: its plain finishes. Read when the car is made."));
TAutoConsoleVariable<float> CVarCarCabinGlow(TEXT("palm.CarCabin.Glow"), 1.f, TEXT("How bright its instruments, switches and light strips are, times this. Read when the car is made."));

// The numbers of the finishes in the stream of the car, and the last three it leaves free.
enum EFinish : uint32 { Frame = 0, Pane = 1, Structure = 2, Skirt = 5, Card = 3, Carpet = 4, Hide = 6, Cloth = 7, Screen = 8, Jamb = 28, Sheet = 25, Outside = 26, Weave = 27, Count = 29 };
enum EPic : int32 { HideCol, HideNor, HideArm, QuiltCol, QuiltNor, QuiltArm, CarpetCol, CarpetNor, CarpetArm, CarbonCol, CarbonNor, CarbonArm, KitCol, KitNor, KitArm, KitGlow, DashGlow, Pics };
const TCHAR* const PicNames[Pics] = {
    TEXT("leather_col"), TEXT("leather_nor_gl"), TEXT("leather_arm"), TEXT("quilt_col"), TEXT("quilt_nor_gl"), TEXT("quilt_arm"), TEXT("carpet_col"), TEXT("carpet_nor_gl"), TEXT("carpet_arm"),
    TEXT("carbon_col"), TEXT("carbon_nor_gl"), TEXT("carbon_arm"), TEXT("kit_col"), TEXT("kit_nor_gl"), TEXT("kit_arm"), TEXT("kit_glow"), TEXT("dash_glow") };

constexpr double HideSize = 10., WeaveSize = 6.4;       // cm: one picture on what has no layout of its own

// The finer pictures of palm.CarSurface, all in Calima.phb: always the colour, the normals and the mask (nothing, occlusion, nothing, gloss). The rubber is there three times: at rest, smeared
// half as far as from one block to the next, and past that.
enum EPack : int32 { FineHide = 0, FineQuilt = 3, FineDash = 6, FineTweed = 9, FineWall = 12, FineTread = 21, Packs = 30 };
constexpr int32 Smears = 3;

// Blocks as the graphics card reads them, every smaller size after the full one.
struct FPacked
{
    int32 W = 0, H = 0;
    EPixelFormat Format = PF_Unknown;
    TArray<TArray<uint8>> Mips;

    // DDS with the header of DirectX 10, BC1 or BC7, nothing else.
    bool Read(TConstArrayView<uint8> Raw)
    {
        if (Raw.Num() < 148) return false;
        const auto Word = [&Raw](int32 At) { uint32 V = 0; FMemory::Memcpy(&V, Raw.GetData() + At, sizeof(V)); return V; };
        const uint32 High = Word(12), Wide = Word(16), Levels = Word(28), Kind = Word(128);
        if (Word(0) != 0x20534444u || Word(84) != 0x30315844u || (Kind != 71u && Kind != 98u)) return false;
        if (Wide < 4u || High < 4u || Wide > 2048u || High > 2048u || !FMath::IsPowerOfTwo(Wide) || !FMath::IsPowerOfTwo(High) || Levels != FMath::FloorLog2(FMath::Max(Wide, High)) + 1u) return false;
        Format = Kind == 71u ? PF_DXT1 : PF_BC7;
        if (!GPixelFormats[Format].Supported) return false;
        int64 At = 148;
        for (uint32 M = 0; M < Levels; ++M)
        {
            const int64 Size = int64((FMath::Max(1u, Wide >> M) + 3u) / 4u) * ((FMath::Max(1u, High >> M) + 3u) / 4u) * (Kind == 71u ? 8 : 16);
            if (At + Size > Raw.Num()) return false;
            Mips.AddDefaulted_GetRef().Append(Raw.GetData() + At, int32(Size));
            At += Size;
        }
        W = int32(Wide); H = int32(High);
        return At == Raw.Num();
    }

    UTexture2D* Make(bool bColour) const
    {
        UTexture2D* const Map = Mips.Num() ? UTexture2D::CreateTransient(W, H, Format) : nullptr;
        if (!Map || !Map->GetPlatformData() || Map->GetPlatformData()->Mips.IsEmpty()) return nullptr;
        Map->SRGB = bColour;
        Map->NeverStream = true;
        Map->AddressX = Map->AddressY = TextureAddress::TA_Wrap;
        for (int32 M = 0; M < Mips.Num(); ++M)
        {
            if (M > 0) Map->GetPlatformData()->Mips.Add(new FTexture2DMipMap(FMath::Max(1, W >> M), FMath::Max(1, H >> M), 1));
            FTexture2DMipMap& Mip = Map->GetPlatformData()->Mips[M];
            void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
            if (M > 0) Data = Mip.BulkData.Realloc(Mips[M].Num());
            FMemory::Memcpy(Data, Mips[M].GetData(), Mips[M].Num());
            Mip.BulkData.Unlock();
        }
        Map->UpdateResource();
        return Map;
    }
};

struct FExtra
{
    FVector Pivot = FVector::ZeroVector;
    PalmCabin::FPiece Piece;
};

struct FStore
{
    PalmPicture::FSizes Pictures[Pics];
    FPacked Packed[Packs];
    bool bFine = false;         // the finer ones, all of them
    int32 Laid = 0;             // tyres whose wall has the layout of the finer picture
    int32 Border = 0;           // triangles of the black border of the panes
    TArray<FExtra> Extras;      // body, left door, right door, steering wheel
    int32 Small = 0;            // triangles laid on
    int32 Changed = 0;          // triangles of the car with a new layout

    static FString Folder() { return FPaths::ProjectDir() / TEXT("Resources/PalmDetail/Cabin"); }

    bool Picture(int32 Index)
    {
        FImage Image;
        const FString Path = Folder() / PicNames[Index] + TEXT(".jpg");
        if (!FPaths::FileExists(Path) || !FImageUtils::LoadImage(*Path, Image)) return false;
        if (Image.Format != ERawImageFormat::BGRA8) Image.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
        const int32 W = Image.SizeX, H = Image.SizeY;
        const TArrayView64<FColor> All = Image.AsBGRA8();
        if (W < 8 || H < 8 || W > 2048 || H > 2048 || !FMath::IsPowerOfTwo(W) || !FMath::IsPowerOfTwo(H) || All.Num() != int64(W) * H) return false;
        TArray<FColor> Dots(All.GetData(), W * H);
        const bool bArm = Index == HideArm || Index == QuiltArm || Index == CarpetArm || Index == CarbonArm || Index == KitArm;
        const bool bData = bArm || Index == HideNor || Index == QuiltNor || Index == CarpetNor || Index == CarbonNor || Index == KitNor;
        // The material wants metal, occlusion, nothing and gloss.
        if (bArm) for (FColor& Dot : Dots) Dot = FColor(Dot.B, Dot.R, 0, 255 - Dot.G);
        PalmPicture::Shrink(MoveTemp(Dots), W, H, bData ? PalmPicture::EUse::Data : PalmPicture::EUse::Colour, Pictures[Index]);
        return Pictures[Index].W == W;
    }

    bool Parts()
    {
        TArray<uint8> Zip, Raw;
        if (!FFileHelper::LoadFileToArray(Zip, *(Folder() / TEXT("Calima.phk")), FILEREAD_Silent) || Zip.Num() < 16 || Zip.Num() > 2 * 1024 * 1024) return false;
        FMemoryReader Head(Zip);
        uint32 Magic = 0, Length = 0, Sum = 0, Many = 0;
        Head << Magic << Length << Sum;
        if (Magic != 0x314b4850u || Length < 8 || Length > 8 * 1024 * 1024) return false;
        Raw.SetNumUninitialized(Length);
        if (!FCompression::UncompressMemory(NAME_Zlib, Raw.GetData(), Length, Zip.GetData() + 12, Zip.Num() - 12) || FCrc::MemCrc32(Raw.GetData(), Length) != Sum) return false;
        FMemoryReader In(Raw);
        In << Many;
        if (Many != 4) return false;
        for (uint32 K = 0; K < Many; ++K)
        {
            FExtra& Each = Extras.AddDefaulted_GetRef();
            float X = 0.f, Y = 0.f, Z = 0.f;
            uint32 Points = 0, Near = 0, Far = 0;
            In << X << Y << Z << Each.Piece.Finish << Points << Near << Far;
            if (In.IsError() || Each.Piece.Finish != Sheet || Points < 3 || Points > 65535 || !Near || Near % 3 || !Far || Far % 3
                || In.Tell() + int64(Points) * sizeof(PalmCabin::FCorner) + (int64(Near) + Far) * sizeof(uint16) > Length) return false;
            Each.Pivot = FVector(X, Y, Z);
            Each.Piece.Corners.SetNumUninitialized(Points);
            In.Serialize(Each.Piece.Corners.GetData(), Points * sizeof(PalmCabin::FCorner));
            for (const PalmCabin::FCorner& At : Each.Piece.Corners)
                for (const float F : At.X)
                    if (!FMath::IsFinite(F) || FMath::Abs(F) > 500.f) return false;
            Each.Piece.Indices[0].SetNumUninitialized(Near);
            Each.Piece.Indices[1].SetNumUninitialized(Far);
            In.Serialize(Each.Piece.Indices[0].GetData(), Near * sizeof(uint16));
            In.Serialize(Each.Piece.Indices[1].GetData(), Far * sizeof(uint16));
            for (int32 L = 0; L < 2; ++L)
                for (const uint16 I : Each.Piece.Indices[L])
                    if (I >= Points) return false;
            // From across the street a single triangle keeps the slot alive.
            Each.Piece.Indices[2].Append(Each.Piece.Indices[1].GetData(), 3);
            Small += int32(Near / 3);
        }
        return !In.IsError() && In.Tell() == Length;
    }

    static bool Unpack(const TCHAR* File, TArrayView<FPacked> Into)
    {
        TArray<uint8> Raw;
        if (!FFileHelper::LoadFileToArray(Raw, *(Folder() / File), FILEREAD_Silent) || Raw.Num() < 8 || Raw.Num() > 16 * 1024 * 1024) return false;
        const auto Word = [&Raw](int64 At) { uint32 V = 0; FMemory::Memcpy(&V, Raw.GetData() + At, sizeof(V)); return V; };
        if (Word(0) != 0x31424850u || Word(4) != uint32(Into.Num())) return false;
        int64 At = 8;
        for (FPacked& Each : Into)
        {
            if (At + 4 > Raw.Num()) return false;
            const int64 Size = Word(At);
            At += 4;
            if (At + Size > Raw.Num() || !Each.Read(MakeArrayView(Raw.GetData() + At, int32(Size)))) return false;
            At += Size;
        }
        return At == Raw.Num();
    }

    bool Load()
    {
        if (!Parts()) return false;
        for (int32 I = 0; I < Pics; ++I) if (!Picture(I)) return false;
        bFine = Unpack(TEXT("Calima.phb"), Packed);            // without them the hides and the tyres stay as they were
        return true;
    }
};
}

struct PalmCabin::FPack { TArray<FPacked> Each; };

namespace
{
FCriticalSection Lock;
TSharedPtr<FStore, ESPMode::ThreadSafe> Store;      // from the first part of a car that is read until it has its materials

TWeakObjectPtr<UMaterialInterface> CardOfDoors;     // from Dress until the doors have it, in the same breath
TWeakObjectPtr<UMaterialInterface> RubberBehind[2];         // and the rear wheels theirs

// The rubber of one axle while it rolls. The pictures are kept here as well: a material holds only the three it shows.
struct FRun
{
    TWeakObjectPtr<UMaterialInstanceDynamic> Of[2];             // the wall and the tread, which both wheels share
    TStrongObjectPtr<UTexture> Maps[2][Smears][3];
    FVector At = FVector::ZeroVector;
    FQuat Stood[4] = { FQuat::Identity, FQuat::Identity, FQuat::Identity, FQuat::Identity };
    double Step = 0.;                                           // cm that go by in one frame, evened out
    int32 Stage = 0;
    float Damp = 1.f;                                           // what the rain leaves of its colour
    bool bSeen = false;
};
// Never taken down: at the end of the game the pictures are gone before it would be.
TArray<FRun>& Runs() { static TArray<FRun>* const All = new TArray<FRun>(); return *All; }
const TCHAR* const MapNames[3] = { TEXT("Albedo"), TEXT("Normals"), TEXT("SurfaceMask") };

TSharedPtr<FStore, ESPMode::ThreadSafe> Held()
{
    FScopeLock Hold(&Lock);
    return Store;
}

FVector3f Place(const PalmCabin::FCorner& C) { return FVector3f(C.X[0], C.X[1], C.X[2]); }

using FPick = TFunctionRef<bool(const FVector3f (&At)[3], const FVector3f& Face)>;

// Takes the triangles that are picked out of From, at every distance. With Size, each side of a thing gets the picture straight on, one per so many cm.
// Both keep a triangle at every distance: a mesh does not like an empty section, and others look for the slots by name.
int32 Take(PalmCabin::FPiece& From, PalmCabin::FPiece& To, double Size, FPick Pick)
{
    TMap<uint32, uint16> Known;
    int32 Moved = 0;
    for (int32 L = 0; L < 3; ++L)
    {
        TArray<uint16> Stay;
        const TArray<uint16>& Was = From.Indices[L];
        Stay.Reserve(Was.Num());
        for (int32 K = 0; K + 2 < Was.Num(); K += 3)
        {
            const FVector3f At[3] = {Place(From.Corners[Was[K]]), Place(From.Corners[Was[K + 1]]), Place(From.Corners[Was[K + 2]])};
            // Faces wind so that the plain cross product looks into the thing.
            const FVector3f Face = -FVector3f::CrossProduct(At[1] - At[0], At[2] - At[0]).GetSafeNormal();
            if (To.Corners.Num() > 65000 || !Pick(At, Face))
            {
                Stay.Append({Was[K], Was[K + 1], Was[K + 2]});
                continue;
            }
            const FVector3f Big = Face.GetAbs();
            const uint32 Axis = Size <= 0. ? 0 : Big.X >= Big.Y && Big.X >= Big.Z ? 0 : Big.Y >= Big.Z ? 1 : 2;
            for (int32 I = 0; I < 3; ++I)
            {
                const uint32 Key = uint32(Was[K + I]) | Axis << 16;
                if (const uint16* const Old = Known.Find(Key)) { To.Indices[L].Add(*Old); continue; }
                PalmCabin::FCorner C = From.Corners[Was[K + I]];
                if (Size > 0.)
                {
                    const FVector3f N(C.X[3], C.X[4], C.X[5]);
                    const FVector3f Right = Axis == 0 ? FVector3f(0.f, 1.f, 0.f) : FVector3f(1.f, 0.f, 0.f);
                    const FVector3f Down = Axis == 2 ? FVector3f(0.f, 1.f, 0.f) : FVector3f(0.f, 0.f, -1.f);
                    FVector3f T = (Right - N * (Right | N)).GetSafeNormal();
                    if (T.IsNearlyZero()) T = (Down - N * (Down | N)).GetSafeNormal();
                    C.X[6] = T.X; C.X[7] = T.Y; C.X[8] = T.Z;
                    // As everywhere on this car, the second tangent runs up the picture.
                    C.X[9] = (FVector3f::CrossProduct(N, T) | Down) > 0.f ? -1.f : 1.f;
                    C.X[10] = float((FVector3f(C.X[0], C.X[1], C.X[2]) | Right) / Size);
                    C.X[11] = float((FVector3f(C.X[0], C.X[1], C.X[2]) | Down) / Size);
                }
                const uint16 New = uint16(To.Corners.Add(C));
                Known.Add(Key, New);
                To.Indices[L].Add(New);
            }
            if (L == 0) ++Moved;
        }
        if (!Moved) return 0;
        if (Stay.Num() < 3) Stay = {Was[0], Was[1], Was[2]};
        if (To.Indices[L].Num() < 3) To.Indices[L].Append(To.Indices[0].GetData(), 3);
        From.Indices[L] = MoveTemp(Stay);
    }
    return Moved;
}
}

namespace
{
FIntVector Spot(const FVector3f& P) { return FIntVector(FMath::RoundToInt(P.X * 50.f), FMath::RoundToInt(P.Y * 50.f), FMath::RoundToInt(P.Z * 50.f)); }

// The points of whatever hangs together with nothing outside of a box, at every distance. That is how the wipers are told from the frame of the screen behind them.
TSet<FIntVector> Loose(const PalmCabin::FPiece& Piece, const FBox3f& Box)
{
    TSet<FIntVector> Found;
    for (const TArray<uint16>& Each : Piece.Indices)
    {
        TMap<FIntVector, int32> Number;
        TArray<int32> Up, Of;
        const auto Top = [&Up](int32 N) { while (Up[N] != N) N = Up[N] = Up[Up[N]]; return N; };
        Of.Reserve(Each.Num());
        for (const uint16 K : Each)
        {
            const FIntVector At = Spot(Place(Piece.Corners[K]));
            const int32* const Old = Number.Find(At);
            const int32 New = Old ? *Old : Up.Num();
            if (!Old) { Up.Add(New); Number.Add(At, New); }
            Of.Add(New);
        }
        for (int32 K = 0; K + 2 < Of.Num(); K += 3)
            for (int32 I = 1; I < 3; ++I) { const int32 A = Top(Of[K]), B = Top(Of[K + I]); Up[A] = B; }
        TBitArray<> Out(false, Up.Num());
        for (const TPair<FIntVector, int32>& Point : Number) if (!Box.IsInsideOrOn(FVector3f(Point.Key) / 50.f)) Out[Top(Point.Value)] = true;
        for (const TPair<FIntVector, int32>& Point : Number) if (!Out[Top(Point.Value)]) Found.Add(Point.Key);
    }
    return Found;
}
}

namespace
{
// The wall of a tyre gets its picture laid round it, once per turn: u goes clockwise as one reads it from outside, v from the tread in to the rim. Its shape stays.
bool Lay(PalmCabin::FPiece& Wall)
{
    float Least = UE_MAX_FLT, Most = 0.f;
    for (const PalmCabin::FCorner& C : Wall.Corners)
    {
        const float R = FMath::Sqrt(C.X[0] * C.X[0] + C.X[2] * C.X[2]);
        Least = FMath::Min(Least, R); Most = FMath::Max(Most, R);
    }
    if (Most - Least < 3.f || Most > 80.f || Wall.Corners.Num() > 20000) return false;
    PalmCabin::FPiece New;
    New.Finish = Wall.Finish;
    TMap<uint32, uint16> Known;
    for (int32 L = 0; L < 3; ++L)
    {
        const TArray<uint16>& Was = Wall.Indices[L];
        for (int32 K = 0; K + 2 < Was.Num(); K += 3)
        {
            const FVector3f Mid = Place(Wall.Corners[Was[K]]) + Place(Wall.Corners[Was[K + 1]]) + Place(Wall.Corners[Was[K + 2]]);
            const float Hand = Mid.Y > 0.f ? 1.f : -1.f, About = FMath::Atan2(Mid.X * Hand, Mid.Z);
            for (int32 I = 0; I < 3; ++I)
            {
                PalmCabin::FCorner C = Wall.Corners[Was[K + I]];
                const float R = FMath::Sqrt(C.X[0] * C.X[0] + C.X[2] * C.X[2]), Turn = FMath::Atan2(C.X[0] * Hand, C.X[2]);
                const int32 Lap = FMath::RoundToInt((About - Turn) / UE_TWO_PI);          // where the round closes
                const uint32 Key = uint32(Was[K + I]) | uint32(Lap + 1) << 16;
                if (const uint16* const Old = Known.Find(Key)) { New.Indices[L].Add(*Old); continue; }
                const FVector3f N(C.X[3], C.X[4], C.X[5]), Round(FMath::Cos(Turn) * Hand, 0.f, -FMath::Sin(Turn)), In(-FMath::Sin(Turn) * Hand, 0.f, -FMath::Cos(Turn));
                const FVector3f T = (Round - N * (Round | N)).GetSafeNormal();
                if (T.IsNearlyZero()) return false;
                C.X[6] = T.X; C.X[7] = T.Y; C.X[8] = T.Z;
                C.X[9] = (FVector3f::CrossProduct(N, T) | In) > 0.f ? -1.f : 1.f;          // the second tangent runs up the picture
                C.X[10] = Turn / UE_TWO_PI + float(Lap);
                C.X[11] = FMath::Clamp((Most - R) / (Most - Least), .004f, .996f);
                const uint16 At = uint16(New.Corners.Add(C));
                Known.Add(Key, At);
                New.Indices[L].Add(At);
            }
        }
        if (New.Indices[L].Num() < 3) return false;
    }
    Wall = MoveTemp(New);
    return true;
}

// The glass of a car is glued in, and a black border baked into its edge hides the glue. It is cut out of the pane itself, all that lies within some centimetres of its open edge, and laid close
// under it in the slot of the dark frame there: so it follows every bend, and the pane mirrors the street over it. From 260 m on nobody sees it.
int32 Edge(const PalmCabin::FPiece& Glass, PalmCabin::FPiece& Under, int32 L)
{
    constexpr float Sink = .14f, Lowest = 80.f;         // cm under the glass; lamps have panes, too, further down
    struct FDot { FVector3f At, Out = FVector3f::ZeroVector; float Level = 1.f; int32 Corner = INDEX_NONE; };
    TArray<FDot> Dots;
    TArray<int32> Tris;
    TMap<FIntVector, int32> Number;
    TMap<uint64, int32> Sides;
    const auto Key = [](int32 A, int32 B) { return uint64(FMath::Min(A, B)) << 32 | uint64(FMath::Max(A, B)); };
    const TArray<uint16>& Was = Glass.Indices[L];
    for (int32 K = 0; K + 2 < Was.Num(); K += 3)
    {
        int32 V[3];
        for (int32 I = 0; I < 3; ++I)
        {
            const PalmCabin::FCorner& C = Glass.Corners[Was[K + I]];
            const FIntVector Cell = Spot(Place(C));
            const int32* const Old = Number.Find(Cell);
            V[I] = Old ? *Old : Dots.AddDefaulted();
            if (!Old) { Number.Add(Cell, V[I]); Dots[V[I]].At = Place(C); }
            Dots[V[I]].Out += FVector3f(C.X[3], C.X[4], C.X[5]);
        }
        if (V[0] == V[1] || V[1] == V[2] || V[0] == V[2] || FMath::Min3(Dots[V[0]].At.Z, Dots[V[1]].At.Z, Dots[V[2]].At.Z) < Lowest) continue;
        Tris.Append(V, 3);
        for (int32 I = 0; I < 3; ++I) ++Sides.FindOrAdd(Key(V[I], V[(I + 1) % 3]));
    }
    TArray<TPair<FVector3f, FVector3f>> Rim;
    for (const TPair<uint64, int32>& Each : Sides) if (Each.Value == 1) Rim.Emplace(Dots[int32(Each.Key >> 32)].At, Dots[int32(Each.Key & 0xffffffffu)].At);
    if (Rim.IsEmpty() || Rim.Num() > 2000 || Under.Corners.IsEmpty()) return 0;
    const auto Off = [&Rim](const FVector3f& At)
    {
        float Far = UE_MAX_FLT;
        for (const TPair<FVector3f, FVector3f>& Side : Rim)
        {
            const FVector3f Way = Side.Value - Side.Key, To = At - Side.Key;
            Far = FMath::Min(Far, (To - Way * FMath::Clamp((To | Way) / FMath::Max(Way.SizeSquared(), 1.e-6f), 0.f, 1.f)).SizeSquared());
        }
        return FMath::Sqrt(Far);
    };
    for (FDot& Dot : Dots)
    {
        Dot.Out = Dot.Out.GetSafeNormal();
        // Wider along the foot of the windscreen, where the wipers lie, and slender round the small panes in the flanks.
        const bool bFlank = FMath::Abs(Dot.At.Y) > 68.f && Dot.At.X > 60.f;
        const float Wide = bFlank ? 2.4f : 4.4f + 2.6f * FMath::Clamp((-112.f - Dot.At.X) / 30.f, 0.f, 1.f);
        Dot.Level = Off(Dot.At) / Wide - 1.f;          // below nothing: it belongs to the border
    }
    const PalmCabin::FCorner Plain = Under.Corners[0];
    const int32 Before = Under.Corners.Num();
    TArray<uint16> Laid;
    TMap<uint64, int32> Cuts;
    const auto Put = [&](const FVector3f& At, const FVector3f& Out)
    {
        const FVector3f N = Out.GetSafeNormal(), P = At - N * Sink;
        FVector3f T = (FVector3f(0.f, 1.f, 0.f) - N * N.Y).GetSafeNormal();
        if (T.IsNearlyZero()) T = (FVector3f(1.f, 0.f, 0.f) - N * N.X).GetSafeNormal();
        PalmCabin::FCorner C = Plain;
        C.X[0] = P.X; C.X[1] = P.Y; C.X[2] = P.Z; C.X[3] = N.X; C.X[4] = N.Y; C.X[5] = N.Z; C.X[6] = T.X; C.X[7] = T.Y; C.X[8] = T.Z; C.X[9] = 1.f;
        return Under.Corners.Add(C);
    };
    for (int32 K = 0; K + 2 < Tris.Num(); K += 3)
    {
        if (Under.Corners.Num() > 65500) { Under.Corners.SetNum(Before); return 0; }         // all of it or none
        // A coarse triangle may reach from edge to edge of a small pane, with every corner on the rim and clear glass between.
        if (L > 0 && FMath::Max3(Dots[Tris[K]].Level, Dots[Tris[K + 1]].Level, Dots[Tris[K + 2]].Level) <= 0.f && Off((Dots[Tris[K]].At + Dots[Tris[K + 1]].At + Dots[Tris[K + 2]].At) / 3.f) > 5.f) continue;
        int32 Shape[6], Many = 0;
        for (int32 I = 0; I < 3; ++I)
        {
            const int32 A = Tris[K + I], B = Tris[K + (I + 1) % 3];
            if (Dots[A].Level <= 0.f)
            {
                if (Dots[A].Corner == INDEX_NONE) Dots[A].Corner = Put(Dots[A].At, Dots[A].Out);
                Shape[Many++] = Dots[A].Corner;
            }
            if ((Dots[A].Level <= 0.f) == (Dots[B].Level <= 0.f)) continue;
            int32& Cut = Cuts.FindOrAdd(Key(A, B), INDEX_NONE);
            const float Part = Dots[A].Level / (Dots[A].Level - Dots[B].Level);
            if (Cut == INDEX_NONE) Cut = Put(FMath::Lerp(Dots[A].At, Dots[B].At, Part), FMath::Lerp(Dots[A].Out, Dots[B].Out, Part));
            Shape[Many++] = Cut;
        }
        for (int32 I = 2; I < Many; ++I) Laid.Append({uint16(Shape[0]), uint16(Shape[I - 1]), uint16(Shape[I])});
    }
    Under.Indices[L].Append(Laid);
    return Laid.Num() / 3;
}
}

bool PalmCabin::Rubber()
{
    const TSharedPtr<FStore, ESPMode::ThreadSafe> Now = Held();
    return Now && Now->bFine;
}

bool PalmCabin::Wants(const FVector& Pivot)
{
    if (Pivot.IsNearlyZero(.01))
    {
        // The body comes first.
        TSharedPtr<FStore, ESPMode::ThreadSafe> Next;
        if (CVarCarCabin.GetValueOnAnyThread() > 0)
        {
            Next = MakeShared<FStore, ESPMode::ThreadSafe>();
            if (!Next->Load())
            {
                Next.Reset();
                UE_LOG(LogTemp, Warning, TEXT("PALM_CAR_CABIN files=missing-or-damaged look=plain"));
            }
        }
        FScopeLock Hold(&Lock);
        Store = Next;
    }
    const TSharedPtr<FStore, ESPMode::ThreadSafe> Now = Held();
    return Now && Now->Extras.ContainsByPredicate([&Pivot](const FExtra& Each) { return Each.Pivot.Equals(Pivot, .5); });
}

bool PalmCabin::Fit(TArray<FPiece>& Pieces, const FVector& Pivot)
{
    const TSharedPtr<FStore, ESPMode::ThreadSafe> Now = Held();
    if (!Now) return false;
    const int32 Part = Now->Extras.IndexOfByPredicate([&Pivot](const FExtra& Each) { return Each.Pivot.Equals(Pivot, .5); });
    const auto Find = [&Pieces](uint32 Finish) { return Pieces.IndexOfByPredicate([Finish](const FPiece& P) { return P.Finish == Finish; }); };
    if (Part == INDEX_NONE)
    {
        const int32 Wall = Find(TyreWall);
        // Switched off from the start, the wall keeps the layout and the shades it came with; switched off later, it has their mean.
        if (!FPalmCarSurface::IsOn() || !Now->bFine || Wall == INDEX_NONE || !Lay(Pieces[Wall])) return false;
        ++Now->Laid;
        return true;
    }
    const auto Split = [&](uint32 Finish, uint32 Into, double Size, FPick Pick)
    {
        const int32 At = Find(Finish);
        if (At == INDEX_NONE || Find(Into) != INDEX_NONE) return;
        FPiece New;
        New.Finish = Into;
        const int32 Moved = Take(Pieces[At], New, Size, Pick);
        if (!Moved) return;
        Now->Changed += Moved;
        Pieces.Add(MoveTemp(New));
    };
    const auto All = [](const FVector3f (&)[3], const FVector3f&) { return true; };
    // A whole finish with a new layout under its old number.
    const auto Again = [&](uint32 Finish, double Size, uint32 Name)
    {
        const int32 At = Find(Finish);
        if (At == INDEX_NONE) return;
        FPiece New;
        New.Finish = Name;
        const int32 Moved = Take(Pieces[At], New, Size, All);
        if (!Moved || New.Corners.Num() > 65000) return;
        Now->Changed += Moved;
        Pieces[At] = MoveTemp(New);
    };
    if (Part == 0)
    {
        // The parts of the car are turned about: ahead is -X in the mesh, and the right is -Y.
        Split(Card, Outside, 0., [](const FVector3f (&P)[3], const FVector3f&)
        {
            const float Low = FMath::Min3(P[0].X, P[1].X, P[2].X), High = FMath::Max3(P[0].X, P[1].X, P[2].X);
            return Low > 74.f || High < -170.f;         // the deck over the engine, and two small pieces in the nose
        });
        const int32 Whole = Find(Structure);
        const TSet<FIntVector> Wipers = Whole == INDEX_NONE ? TSet<FIntVector>() : Loose(Pieces[Whole], FBox3f(FVector3f(-136.f, -84.f, 95.f), FVector3f(-84.f, 84.f, 107.f)));
        Split(Structure, Weave, WeaveSize, [&Wipers](const FVector3f (&P)[3], const FVector3f&)
        {
            for (const FVector3f& At : P)
                if (At.X < -150.f || At.X > 92.f || FMath::Abs(At.Y) > 84.f || At.Z < 8.f || At.Z > 134.f) return false;
            return !Wipers.Contains(Spot(P[0]));
        });
        Again(Jamb, HideSize, Jamb);
        if (const int32 Panes = Find(Pane), Dark = Find(Structure); FPalmCarSurface::IsOn() && Panes != INDEX_NONE && Dark != INDEX_NONE) Now->Border = Edge(Pieces[Panes], Pieces[Dark], 0) + Edge(Pieces[Panes], Pieces[Dark], 1);
    }
    else if (Part < 3)
    {
        const float In = Part == 1 ? -1.f : 1.f;        // towards the middle of the car, in the mesh of this door
        Split(Frame, Jamb, HideSize, [In](const FVector3f (&)[3], const FVector3f& Face) { return Face.Y * In > .35f; });
    }
    else Again(Structure, WeaveSize, Weave);
    Pieces.Add(Now->Extras[Part].Piece);
    return true;
}

void PalmCabin::Dress(UObject* Owner, TArrayView<UMaterialInterface*> Materials)
{
    check(IsInGameThread());
    TSharedPtr<FStore, ESPMode::ThreadSafe> Now;
    {
        FScopeLock Hold(&Lock);
        Now = MoveTemp(Store);
        Store.Reset();
    }
    if (!Now || Materials.Num() < int32(Count)) return;
    Materials[Outside] = Materials[Card];
    Materials[Weave] = Materials[Sheet] = Materials[Structure];
    UMaterialInterface* const Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/World/Materials/M_Palm_Solid.M_Palm_Solid"));
    UTexture2D* Made[Pics] = {};
    int32 Kb = 0;
    for (int32 I = 0; Base && I < Pics; ++I)
    {
        Made[I] = PalmPicture::Make(Now->Pictures[I]);
        if (!Made[I]) return;
        for (const TArray<uint8>& Mip : Now->Pictures[I].Mips) Kb += Mip.Num() / 1024;
    }
    if (!Base) return;
    UTexture2D* Fine[Packs] = {};
    bool bFine = Now->bFine;
    int32 FineKb = 0;
    for (int32 I = 0; I < Packs && bFine; ++I)
    {
        bFine = (Fine[I] = Now->Packed[I].Make(I % 3 == 0)) != nullptr;
        for (const TArray<uint8>& Mip : Now->Packed[I].Mips) FineKb += Mip.Num();
    }
    FineKb = bFine ? FineKb / 1024 : 0;
    const float Glow = FMath::Max(0.f, CVarCarCabinGlow.GetValueOnGameThread());
    int32 Worn = 0;
    const auto Skin = [&](uint32 Finish, int32 Col, int32 Nor, int32 Arm, float U, float V, const FLinearColor& Tint, int32 Lit = INDEX_NONE, float Light = 0.f)
    {
        UMaterialInstanceDynamic* const Mat = UMaterialInstanceDynamic::Create(Base, Owner);
        if (!Mat) return;
        Mat->SetTextureParameterValue(TEXT("Albedo"), Made[Col]);
        if (Nor != INDEX_NONE) Mat->SetTextureParameterValue(TEXT("Normals"), Made[Nor]);
        if (Arm != INDEX_NONE) Mat->SetTextureParameterValue(TEXT("SurfaceMask"), Made[Arm]);
        if (Lit != INDEX_NONE) Mat->SetTextureParameterValue(TEXT("EmissiveMap"), Made[Lit]);
        Mat->SetScalarParameterValue(TEXT("UseSurfaceMask"), Arm != INDEX_NONE ? 1.f : 0.f);
        Mat->SetVectorParameterValue(TEXT("MaskMinimum"), FLinearColor(0.f, 0.f, 0.f, 0.f));
        Mat->SetVectorParameterValue(TEXT("MaskMaximum"), FLinearColor(1.f, 1.f, 1.f, 1.f));
        Mat->SetScalarParameterValue(TEXT("Metallic"), 0.f);
        Mat->SetScalarParameterValue(TEXT("Roughness"), .16f);
        Mat->SetScalarParameterValue(TEXT("Opacity"), 1.f);
        Mat->SetVectorParameterValue(TEXT("Tint"), Tint);
        Mat->SetVectorParameterValue(TEXT("Glow"), Lit != INDEX_NONE ? FLinearColor(Light, Light, Light) * Glow : FLinearColor::Black);
        Mat->SetVectorParameterValue(TEXT("UVScale"), FLinearColor(U, V, 0.f, 0.f));
        Mat->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor::Black);
        Materials[Finish] = Mat;
        ++Worn;
    };
    // One step of u and v on the car is about 1.5 by 0.8 cm on hide, 3 by 3.5 on the seats' middle and 3.7 by 2.8 on the floor.
    // The doors get one like the dashboard, apart from it, for a cloth of their own.
    CardOfDoors.Reset();
    for (TWeakObjectPtr<UMaterialInterface>& Each : RubberBehind) Each.Reset();
    if (bFine)
    {
        UMaterialInterface* const Kept = Materials[Card];
        Skin(Card, HideCol, HideNor, HideArm, .1f, .052f, FLinearColor(.040f, .038f, .039f));
        if (Materials[Card] != Kept) { CardOfDoors = Materials[Card]; --Worn; }
    }
    Skin(Card, HideCol, HideNor, HideArm, .1f, .052f, FLinearColor(.040f, .038f, .039f));
    Skin(Hide, HideCol, HideNor, HideArm, .108f, .058f, FLinearColor(.40f, .138f, .050f));
    Skin(Jamb, HideCol, HideNor, HideArm, 1.f, 1.f, FLinearColor(.055f, .050f, .049f));
    Skin(Cloth, QuiltCol, QuiltNor, QuiltArm, .2525f, .29f, FLinearColor::White);
    Skin(Carpet, CarpetCol, CarpetNor, CarpetArm, .374f, .281f, FLinearColor(.105f, .098f, .096f));
    // Sixteen tows to a picture: laid this close, each is under two millimetres wide.
    Skin(Weave, CarbonCol, CarbonNor, CarbonArm, 2.2f, 2.2f, FLinearColor(.36f, .37f, .40f));
    Skin(Sheet, KitCol, KitNor, KitArm, 1.f, 1.f, FLinearColor::White, KitGlow, 1.7f);
    // The picture of the instruments replaces the one it came with, on the same outline. Its glass has no grain.
    Skin(Screen, DashGlow, INDEX_NONE, INDEX_NONE, 1.f, 1.f, FLinearColor(.12f, .12f, .12f), DashGlow, 2.6f);
    if (UMaterialInstanceDynamic* const Glass = Cast<UMaterialInstanceDynamic>(Materials[Screen]))
    {
        TArray<FColor> Plane;
        Plane.Init(FColor(128, 128, 255, 255), 16);
        PalmPicture::FSizes Flat;
        PalmPicture::Shrink(MoveTemp(Plane), 4, 4, PalmPicture::EUse::Data, Flat);
        if (UTexture2D* const Even = PalmPicture::Make(Flat)) Glass->SetTextureParameterValue(TEXT("Normals"), Even);
    }
    // What each takes of the light. The mask says how smooth a place is, from .x of these to .y; so its creases and pores can be told apart further without another picture.
    const auto Finer = [&](uint32 Finish, const FLinearColor& Tint, const FVector2f& Smooth, const FVector2f& Open)
    {
        FPalmCarSurface(Cast<UMaterialInstanceDynamic>(Materials[Finish])).Colour(TEXT("Tint"), Tint)
            .Colour(TEXT("MaskMinimum"), FLinearColor(0.f, Open.X, Smooth.X, 0.f)).Colour(TEXT("MaskMaximum"), FLinearColor(1.f, Open.Y, Smooth.Y, 1.f));
    };
    // The finer pictures say all of it themselves. Everything of a material in one go: it remembers what was there before as the old look.
    const auto Drawn = [&](UMaterialInterface* Of, int32 First, float U, float V, const FLinearColor& Tint = FLinearColor::White)
    {
        FPalmCarSurface(Cast<UMaterialInstanceDynamic>(Of)).Picture(MapNames[0], Fine[First]).Picture(MapNames[1], Fine[First + 1]).Picture(MapNames[2], Fine[First + 2])
            .Colour(TEXT("Tint"), Tint).Colour(TEXT("UVScale"), FLinearColor(U, V, 0.f, 0.f));
    };
    const FLinearColor Black8(.08f, .08f, .08f);          // of the tyres, a third darker than drawn: as dark as they were, or the sun makes them grey
    const FLinearColor Lift8(.125f, .125f, .125f);        // the dark ones are written brighter than they are: LIFT in calima_finer.py
    if (bFine)
    {
        Drawn(Materials[Hide], FineHide, .054f, .0145f);            // one picture is 29 by 58 cm
        Drawn(Materials[Cloth], FineQuilt, .2525f, .29f);           // the diamonds stay where they were
        Drawn(Materials[Card], FineDash, .075f, .0415f, Lift8);
        Drawn(Materials[Jamb], FineDash, .48f, .48f, FLinearColor(.1125f, .11f, .11f));
        Drawn(CardOfDoors.Get(), FineTweed, .075f, .0415f, FLinearColor(.25f, .25f, .25f));
        // Tows of three and a half millimetres, which one can see from the kerb, under a clear coat.
        FPalmCarSurface(Cast<UMaterialInstanceDynamic>(Materials[Weave])).Colour(TEXT("Tint"), FLinearColor(.42f, .43f, .46f)).Colour(TEXT("UVScale"), FLinearColor(1.15f, 1.15f, 0.f, 0.f))
            .Colour(TEXT("MaskMinimum"), FLinearColor(0.f, 0.f, 0.f, 0.f)).Colour(TEXT("MaskMaximum"), FLinearColor(1.f, 1.f, 1.26f, 1.f));
    }
    else
    {
        Finer(Card, FLinearColor(.034f, .0325f, .0335f), FVector2f(-.38f, .92f), FVector2f(-.35f, .98f));          // the shelf under the windscreen: dull, so that it does not go white in the sun
        Finer(Jamb, FLinearColor(.050f, .046f, .045f), FVector2f(-.38f, 1.f), FVector2f(-.35f, 1.f));
        Finer(Hide, FLinearColor(.335f, .102f, .034f), FVector2f(-.42f, 1.22f), FVector2f(-.45f, 1.04f));
        Finer(Weave, FLinearColor(.30f, .31f, .335f), FVector2f(0.f, 1.18f), FVector2f(0.f, 1.f));                 // under a clear coat
    }
    // The blade along the sills: satin metal, and not the light grey of a plastic one.
    FPalmCarSurface(Cast<UMaterialInstanceDynamic>(Materials[Skirt])).Colour(TEXT("Tint"), FLinearColor(.205f, .210f, .222f)).Number(TEXT("Metallic"), .95f).Number(TEXT("Roughness"), .36f);
    int32 Rubbers = 0;
    if (bFine && Now->Laid == 4)
    {
        TArray<FRun>& All = Runs();
        All.RemoveAll([](const FRun& Each) { return !Each.Of[0].IsValid(); });
        UMaterialInstanceDynamic* const Front[2] = { Cast<UMaterialInstanceDynamic>(Materials[TyreWall]), Cast<UMaterialInstanceDynamic>(Materials[TyreTread]) };
        // The picture that the wall came with belongs to the layout that Lay has replaced: without palm.CarSurface it has the even shade of that.
        if (Front[0])
        {
            TArray<FColor> Dots;
            Dots.Init(FColor(188, 188, 188, 255), 16);
            PalmPicture::FSizes Sizes;
            PalmPicture::Shrink(MoveTemp(Dots), 4, 4, PalmPicture::EUse::Colour, Sizes);
            if (UTexture2D* const Grey = PalmPicture::Make(Sizes)) Front[0]->SetTextureParameterValue(TEXT("Albedo"), Grey);
        }
        for (int32 Axle = 0; Axle < 2 && Front[0] && Front[1]; ++Axle)
        {
            FRun Mine;
            for (int32 K = 0; K < 2; ++K)
            {
                UMaterialInstanceDynamic* Mat = Front[K];
                if (Axle == 1)
                {
                    Mat = UMaterialInstanceDynamic::Create(Front[K]->Parent, Owner);
                    if (!Mat) break;
                    RubberBehind[K] = Mat;
                }
                Mine.Of[K] = Mat;
            }
            if (!Mine.Of[0].IsValid() || !Mine.Of[1].IsValid()) break;
            All.Add(MoveTemp(Mine));
        }
        // The rear ones copy those in front as they were, before either of them remembers that as its old look.
        for (int32 K = 0; K < 2 && Front[0] && Front[1]; ++K)
            if (UMaterialInstanceDynamic* const Mat = Cast<UMaterialInstanceDynamic>(RubberBehind[K].Get())) Mat->CopyMaterialUniformParameters(Front[K]);
        for (FRun& Mine : All)
        {
            if (Mine.Maps[0][0][0].IsValid()) continue;         // of another car
            for (int32 K = 0; K < 2; ++K)
            {
                const int32 First = K == 0 ? FineWall : FineTread;
                FPalmCarSurface(Mine.Of[K].Get()).Picture(TEXT("Albedo"), Fine[First]).Picture(TEXT("Normals"), Fine[First + 1]).Picture(TEXT("SurfaceMask"), Fine[First + 2])
                    .Number(TEXT("UseSurfaceMask"), 1.f).Colour(TEXT("Tint"), Black8);
                for (int32 S = 0; S < Smears; ++S) for (int32 M = 0; M < 3; ++M) Mine.Maps[K][S][M].Reset(Fine[First + S * 3 + M]);
                ++Rubbers;
            }
        }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_CAR_CABIN finishes=%d relaid=%d small_parts=%d pictures=%d texture_kb=%d"), Worn, Now->Changed, Now->Small, int32(Pics), Kb);
    UE_LOG(LogTemp, Display, TEXT("PALM_CARSURFACE ready on=%d rubber=%d border=%d texture_kb=%d"), FPalmCarSurface::IsOn() ? 1 : 0, Rubbers, Now->Border, FineKb);
}

UMaterialInterface* PalmCabin::DoorCard() { return CardOfDoors.Get(); }

UMaterialInterface* PalmCabin::RearRubber(uint32 Finish)
{
    return Finish == TyreWall ? RubberBehind[0].Get() : Finish == TyreTread ? RubberBehind[1].Get() : nullptr;
}

void PalmCabin::Soak(float Wet)
{
    // A film of water takes about half of what so dark a thing scatters; M_PalmWheel takes four tenths, and so does this.
    const float Share = 1.f - .4f * FMath::RoundToFloat(FMath::Clamp(Wet, 0.f, 1.f) * 16.f) / 16.f;
    for (FRun& Each : Runs())
    {
        if (Each.Damp == Share) continue;
        Each.Damp = Share;
        for (const TWeakObjectPtr<UMaterialInstanceDynamic>& Of : Each.Of) FPalmCarSurface::Dim(Of.Get(), TEXT("Tint"), Share);
    }
}

TSharedPtr<PalmCabin::FPack, ESPMode::ThreadSafe> PalmCabin::Open(const TCHAR* File, int32 Many)
{
    TSharedPtr<FPack, ESPMode::ThreadSafe> Pack = MakeShared<FPack, ESPMode::ThreadSafe>();
    Pack->Each.SetNum(Many);
    if (!FStore::Unpack(File, Pack->Each)) Pack.Reset();
    return Pack;
}

UTexture2D* PalmCabin::Hang(const FPack& Pack, int32 Index, bool bColour) { return Pack.Each.IsValidIndex(Index) ? Pack.Each[Index].Make(bColour) : nullptr; }

namespace
{
// One axle: whichever wheels wear its rubber.
void RollAxle(FRun& Mine, TConstArrayView<TObjectPtr<UStaticMeshComponent>> Wheel, int32 Slot)
{
    // How far the rubber goes by: as the wheel turns about its axle, or, since that says nothing past half a round, as far as the car goes. A locked one stands still.
    double Turned = 0.;
    FVector At = Mine.At;
    bool bWorn = false;
    for (int32 K = 0; K < 4; ++K)
    {
        if (!Wheel[K] || Wheel[K]->GetMaterial(Slot) != Mine.Of[0].Get()) continue;
        const FQuat Now = Wheel[K]->GetRelativeRotation().Quaternion(), Since = Mine.Stood[K].Inverse() * Now;
        Turned = FMath::Max(Turned, 2. * FMath::Atan2(FMath::Abs(Since.Y), FMath::Abs(Since.W)));
        Mine.Stood[K] = Now;
        if (!bWorn) At = Wheel[K]->GetComponentLocation();
        bWorn = true;
    }
    if (!bWorn) return;
    const double Step = !Mine.bSeen || Turned < .002 ? 0. : FMath::Max(Turned * 40.9, FVector::Dist(At, Mine.At));
    Mine.At = At;
    Mine.bSeen = true;
    Mine.Step += (FMath::Min(Step, 50.) - Mine.Step) * .4;        // frames are not equally long
    Mine.Stage = PalmCabin::SmearOf(Mine.Step, Mine.Stage);
    if (!FPalmCarSurface::IsOn()) return;           // that has put the old pictures back
    for (int32 K = 0; K < 2; ++K)
    {
        UMaterialInstanceDynamic* const Mat = Mine.Of[K].Get();
        UTexture* Shown = nullptr;
        if (!Mat || !Mat->GetTextureParameterValue(FHashedMaterialParameterInfo(MapNames[0]), Shown) || Shown == Mine.Maps[K][Mine.Stage][0].Get()) continue;
        bool bOurs = false;
        for (int32 S = 0; S < Smears; ++S) bOurs |= Shown == Mine.Maps[K][S][0].Get();
        if (bOurs) for (int32 M = 0; M < 3; ++M) Mat->SetTextureParameterValue(MapNames[M], Mine.Maps[K][Mine.Stage][M].Get());
    }
}
}

void PalmCabin::Roll(TConstArrayView<TObjectPtr<UStaticMeshComponent>> Wheel)
{
    static const FName Rubber(TEXT("Calima_18"));
    const int32 Slot = Wheel.Num() == 4 && Wheel[0] ? Wheel[0]->GetMaterialIndex(Rubber) : INDEX_NONE;
    if (Slot != INDEX_NONE) for (FRun& Each : Runs()) RollAxle(Each, Wheel, Slot);
}
