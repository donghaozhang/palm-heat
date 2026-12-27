#include "PalmCabinDress.h"

#include "PalmPicture.h"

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

namespace
{
TAutoConsoleVariable<int32> CVarCarCabin(TEXT("palm.CarCabin"), 1,
    TEXT("The leather, cloth, carbon, instruments and small parts inside the Calima R. 0: its plain finishes. Read when the car is made."));
TAutoConsoleVariable<float> CVarCarCabinGlow(TEXT("palm.CarCabin.Glow"), 1.f, TEXT("How bright its instruments, switches and light strips are, times this. Read when the car is made."));

// The numbers of the finishes in the stream of the car, and the last three it leaves free.
enum EFinish : uint32 { Frame = 0, Structure = 2, Card = 3, Carpet = 4, Hide = 6, Cloth = 7, Screen = 8, Jamb = 28, Sheet = 25, Outside = 26, Weave = 27, Count = 29 };
enum EPic : int32 { HideCol, HideNor, HideArm, QuiltCol, QuiltNor, QuiltArm, CarpetCol, CarpetNor, CarpetArm, CarbonCol, CarbonNor, CarbonArm, KitCol, KitNor, KitArm, KitGlow, DashGlow, Pics };
const TCHAR* const PicNames[Pics] = {
    TEXT("leather_col"), TEXT("leather_nor_gl"), TEXT("leather_arm"), TEXT("quilt_col"), TEXT("quilt_nor_gl"), TEXT("quilt_arm"), TEXT("carpet_col"), TEXT("carpet_nor_gl"), TEXT("carpet_arm"),
    TEXT("carbon_col"), TEXT("carbon_nor_gl"), TEXT("carbon_arm"), TEXT("kit_col"), TEXT("kit_nor_gl"), TEXT("kit_arm"), TEXT("kit_glow"), TEXT("dash_glow") };

constexpr double HideSize = 10., WeaveSize = 6.4;       // cm: one picture on what has no layout of its own

struct FExtra
{
    FVector Pivot = FVector::ZeroVector;
    PalmCabin::FPiece Piece;
};

struct FStore
{
    PalmPicture::FSizes Pictures[Pics];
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

    bool Load()
    {
        if (!Parts()) return false;
        for (int32 I = 0; I < Pics; ++I) if (!Picture(I)) return false;
        return true;
    }
};

FCriticalSection Lock;
TSharedPtr<FStore, ESPMode::ThreadSafe> Store;      // from the first part of a car that is read until it has its materials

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
    if (Part == INDEX_NONE) return false;
    const auto Find = [&Pieces](uint32 Finish) { return Pieces.IndexOfByPredicate([Finish](const FPiece& P) { return P.Finish == Finish; }); };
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
    UE_LOG(LogTemp, Display, TEXT("PALM_CAR_CABIN finishes=%d relaid=%d small_parts=%d pictures=%d texture_kb=%d"), Worn, Now->Changed, Now->Small, int32(Pics), Kb);
}
